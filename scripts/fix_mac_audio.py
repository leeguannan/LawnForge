#!/usr/bin/env python3
"""macOS 音频格式检查与转码脚本。

macOS CoreAudio（AudioDecoder.mm）原生不支持 .ogg 解码，而游戏资源中大量
BGM / 音效为 .ogg 或伪装成 .lz 的 Ogg Vorbis（同一份音频常同时存在两种扩展名）。
本脚本：

1. 扫描 PlantsVsZombies/Resources/resources/ 下的 *.ogg 与 *.lz 文件；
2. 按基名归并后，调用 ffmpeg 转为 44.1kHz / 128kbps CBR 的 .mp3（同名 .mp3 已存在
   且不旧于所有源文件时跳过）；
3. 将 MusicPath.xml 中 .ogg 与 .lz 扩展名统一改写为 .mp3；
4. --check 模式报告 .ogg / .lz 数量以及 MusicPath.xml 中残留的非 .mp3 引用。

资源包仅含加密清单（*.reanim.compiled）时，在非 --check 模式下会先调用
scripts/pvz_crypto.py 的解密逻辑，把 TextPath / ImagePath / MusicPath /
AnimationPath 四个清单解出对应的明文 .xml，再继续转码与映射替换。因此按
方案 A 解压资源包后，只需一条 `python3 scripts/fix_mac_audio.py` 即可完成资源适配。

用法：
    python3 scripts/fix_mac_audio.py            # 解密清单 + 转码 + 映射更新
    python3 scripts/fix_mac_audio.py --check    # 仅检查，不修改任何文件
"""

import argparse
import os
import re
import shutil
import subprocess
import sys

ROOT = "PlantsVsZombies/Resources/resources"
TEXT_DIR = os.path.join(ROOT, "Text")
MUSIC_PATH_XML = os.path.join(TEXT_DIR, "MusicPath.xml")
AUDIO_EXTENSIONS = (".ogg", ".mp3", ".wav", ".aiff", ".aif", ".m4a")
SOURCE_EXTENSIONS = (".ogg", ".lz")

# 资源清单：加密输入为 <Name>.reanim.compiled，明文输出为 <Name>.xml
MANIFEST_NAMES = ("TextPath", "ImagePath", "MusicPath", "AnimationPath")
ENCRYPTED_SUFFIX = ".reanim.compiled"

# scripts/ 目录，用于导入同目录下的 pvz_crypto 解密实现
SCRIPTS_DIR = os.path.dirname(os.path.abspath(__file__))


def decrypt_manifest(cipher_path, plain_path):
    """调用 pvz_crypto.py 的 decrypt 逻辑，把单个加密清单解密为明文文件。"""
    if SCRIPTS_DIR not in sys.path:
        sys.path.insert(0, SCRIPTS_DIR)
    import pvz_crypto  # noqa: E402  (同目录脚本，按需导入)

    with open(cipher_path, "rb") as f:
        data = f.read()
    plain = pvz_crypto.decrypt(data)
    with open(plain_path, "wb") as f:
        f.write(plain)
    return len(plain)


def prepare_plain_manifests(text_dir=TEXT_DIR, dry_run=False):
    """资源包仅含 *.reanim.compiled 时，自动解密生成四个明文 .xml 清单。

    逐个清单判断：明文 .xml 已存在则跳过（不覆盖用户已适配的文件）；不存在但
    存在同名 *.reanim.compiled 则解密生成；两者都没有记为 missing。
    返回 (generated, skipped, missing)：
      generated —— 本次（--check 时为预演将）解出的明文清单名；
      skipped   —— 明文 .xml 已存在而跳过的清单名；
      missing   —— 解密失败、或既无明文也无密文的清单名。
    dry_run（--check 模式）下不写任何文件。
    """
    generated, skipped, missing = [], [], []
    for name in MANIFEST_NAMES:
        xml_path = os.path.join(text_dir, name + ".xml")
        cipher_path = os.path.join(text_dir, name + ".reanim.compiled")
        if os.path.exists(xml_path):
            skipped.append(name)
            continue
        if not os.path.isfile(cipher_path):
            missing.append(name)
            continue
        if not dry_run:
            try:
                decrypt_manifest(cipher_path, xml_path)
            except (OSError, ValueError) as exc:
                print(f"ERROR: failed to decrypt {cipher_path}: {exc}", file=sys.stderr)
                missing.append(name)
                continue
        generated.append(name)
    return generated, skipped, missing


def find_source_files(root, extensions=SOURCE_EXTENSIONS):
    """返回按扩展名分类的源音频列表：{"ogg": [...], "lz": [...]}。"""
    found = {ext.lstrip("."): [] for ext in extensions}
    if not os.path.isdir(root):
        return found
    for dirpath, _dirnames, filenames in os.walk(root):
        for fn in filenames:
            ext = os.path.splitext(fn)[1].lower()
            if ext.lstrip(".") in found:
                found[ext.lstrip(".")].append(os.path.join(dirpath, fn))
    for key in found:
        found[key].sort()
    return found


def plan_conversions(sources):
    """按 .mp3 目标路径归并源文件，返回 [(mp3_path, [sources...]), ...]。

    同一份音频可能同时有 .ogg 与 .lz 两个副本，它们都指向同一个 .mp3；
    只有在 .mp3 不存在或旧于其中任一源文件时才需要转码。
    """
    groups = {}
    for p in sources:
        groups.setdefault(os.path.splitext(p)[0] + ".mp3", []).append(p)
    return sorted(groups.items())


def convert_group(mp3_path, group, bitrate="128k"):
    newest = max(os.path.getmtime(p) for p in group)
    if os.path.exists(mp3_path) and os.path.getmtime(mp3_path) >= newest:
        return mp3_path, False
    # 以最新的一份源文件为准转码（.ogg 与 .lz 都是 Ogg Vorbis）
    source = max(group, key=os.path.getmtime)
    cmd = [
        "ffmpeg", "-y", "-loglevel", "error",
        "-i", source, "-ar", "44100", "-b:a", bitrate,
        mp3_path,
    ]
    subprocess.run(cmd, check=True)
    return mp3_path, True


# 匹配 XML 属性 name="value" / name='value'（以及非标准无引号写法），
# 只吞掉等号右侧的属性值，不越界到标签结束符 / 或下一个属性。
_ATTR_RE = re.compile(
    r'(?P<prefix>[A-Za-z_][A-Za-z0-9_.:-]*\s*=\s*)'
    r'(?:(?P<quote>["\'])(?P<qvalue>[^"\']*)(?P=quote)'          # 带引号的值
    r'|(?P<uvalue>[^"\'\s<>/]+))'                                # 无引号的值（遇到 / 或空白即止）
)


_AUDIO_VALUE_RE = re.compile(r'\.(ogg|lz|wav|aiff|aif|m4a)$', re.IGNORECASE)


def analyze_music_path_xml(music_xml, root=ROOT):
    """统计 MusicPath.xml 的属性引用：总条目数、非 .mp3 音频引用、缺失的 .mp3。"""
    total = 0
    non_mp3 = []
    missing = []
    if not os.path.exists(music_xml):
        return total, non_mp3, missing
    with open(music_xml, "r", encoding="utf-8", errors="surrogateescape") as f:
        text = f.read()
    for m in _ATTR_RE.finditer(text):
        v = m.group("qvalue") if m.group("quote") is not None else m.group("uvalue")
        if "/" not in v:
            continue
        ext = os.path.splitext(v)[1].lower()
        if ext == ".xml":
            continue
        total += 1
        if ext != ".mp3":
            non_mp3.append(v)
            continue
        rel = v[len("resources/"):] if v.startswith("resources/") else v
        if not os.path.exists(os.path.join(root, rel)):
            missing.append(v)
    return total, non_mp3, missing


def rewrite_music_path_xml(music_xml, source_paths, dry_run=False):
    """把 MusicPath.xml 中指向 .ogg / .lz 的属性值改为对应 .mp3 文件名。

    MusicPath.xml 由 tinyxml2 解析：每个资源是一条带属性的 XML 元素
    （形如 <Music name="bgm_day" value="bgm_day.ogg"/>），属性值也可能写在
    双引号/单引号内，或（非标准写法）无引号。这里用正则只替换属性值中以
    .ogg 结尾的部分，保留标签、属性名、引号、缩进与换行；不依赖 key=value 行假设。
    """
    replacements = 0
    if not os.path.exists(music_xml):
        return replacements, False

    # 只为“确实已有对应 .mp3 产物”的音频改写映射，避免把转换失败的条目也指向不存在的文件
    converted_bases = set()
    for p in source_paths:
        mp3 = os.path.splitext(p)[0] + ".mp3"
        if os.path.exists(mp3) or dry_run:
            converted_bases.add(os.path.splitext(os.path.basename(p))[0])

    with open(music_xml, "r", encoding="utf-8", errors="surrogateescape") as f:
        text = f.read()

    if not converted_bases:
        return replacements, True

    def _repl(m):
        nonlocal replacements
        quoted = m.group("quote") is not None
        v = m.group("qvalue") if quoted else m.group("uvalue")
        base, ext = os.path.splitext(v)
        if ext.lower() not in (".ogg", ".lz"):
            return m.group(0)
        # 只剥离一次扩展名：mainmusic.mo3.1.lz -> mainmusic.mo3.1
        if os.path.basename(base) not in converted_bases:
            return m.group(0)
        replacements += 1
        if quoted:
            return m.group("prefix") + m.group("quote") + base + ".mp3" + m.group("quote")
        return m.group("prefix") + base + ".mp3"

    new_text, _count = _ATTR_RE.subn(_repl, text)
    if replacements and not dry_run:
        with open(music_xml, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write(new_text)
    return replacements, True


def main(argv=None):
    parser = argparse.ArgumentParser(description="macOS .ogg/.lz -> .mp3 转码并同步 MusicPath.xml")
    parser.add_argument("--check", action="store_true", help="仅检查数量，不执行转码/修改")
    parser.add_argument("--bitrate", default="128k", help="输出码率（默认 128k）")
    args = parser.parse_args(argv)

    if not os.path.isdir(ROOT):
        print(f"错误：找不到资源目录 {ROOT!r}，请在仓库根目录执行。", file=sys.stderr)
        return 2

    # 资源包仅含加密清单时，先解出四个明文 .xml，供后续 MusicPath.xml 重写使用
    generated, _skipped, missing = prepare_plain_manifests(TEXT_DIR, dry_run=args.check)
    if generated:
        verb = "would decrypt" if args.check else "decrypted"
        print(f"Resource manifests {verb}: {', '.join(n + '.xml' for n in generated)}")
    if missing:
        print(
            "WARNING: manifest(s) missing (no plaintext .xml nor encrypted .reanim.compiled): "
            + ", ".join(missing),
            file=sys.stderr,
        )

    by_ext = find_source_files(ROOT)
    ogg_files = by_ext.get("ogg", [])
    lz_files = by_ext.get("lz", [])
    source_files = sorted(ogg_files + lz_files)
    checked = sum(1 for _d, _s, fns in os.walk(ROOT) for fn in fns if fn.lower().endswith(AUDIO_EXTENSIONS))
    mp3_files = sum(1 for _d, _s, fns in os.walk(ROOT) for fn in fns if fn.lower().endswith(".mp3"))
    print(f"Audio files under {ROOT}: {checked} (ogg: {len(ogg_files)}, lz: {len(lz_files)}, mp3: {mp3_files})")
    if args.check:
        for p in ogg_files:
            print(f"  OGG: {p}")
        for p in lz_files:
            print(f"  LZ: {p}")
        total, non_mp3, missing = analyze_music_path_xml(MUSIC_PATH_XML)
        print(f"MusicPath.xml: entries={total}, non-mp3 references={len(non_mp3)}, missing .mp3={len(missing)}")
        for v in non_mp3[:20]:
            print(f"  NON-MP3: {v}")
        for v in missing[:20]:
            print(f"  MISSING: {v}")
        return 0

    if not source_files:
        # 没有源音频仍需确保 MusicPath.xml 已生成（上面已完成解密）；无需转码
        print("No .ogg/.lz files found; nothing to transcode.")
        return 0

    if shutil.which("ffmpeg") is None:
        print("错误：未找到 ffmpeg，请先安装（brew install ffmpeg）。", file=sys.stderr)
        return 3

    failures = 0
    converted_count = 0
    for mp3_path, group in plan_conversions(source_files):
        try:
            _out, converted = convert_group(mp3_path, group, args.bitrate)
            converted_count += int(converted)
            label = "converted" if converted else "up-to-date"
            print(f"{label}: {' + '.join(group)} -> {mp3_path}")
        except subprocess.CalledProcessError as exc:
            failures += 1
            print(f"FAILED: {mp3_path}: {exc}", file=sys.stderr)

    available_sources = [p for p in source_files if os.path.exists(os.path.splitext(p)[0] + ".mp3")]
    replacements, exists = rewrite_music_path_xml(MUSIC_PATH_XML, available_sources)
    if not exists:
        print(f"WARNING: {MUSIC_PATH_XML} not found; extension mapping unchanged.")
    else:
        print(f"MusicPath.xml: updated {replacements} line(s) referencing .ogg/.lz -> .mp3")
    total, non_mp3, missing = analyze_music_path_xml(MUSIC_PATH_XML)
    print(f"MusicPath.xml: entries={total}, non-mp3 references={len(non_mp3)}, missing .mp3={len(missing)}")

    print(f"Done. ogg={len(ogg_files)}, lz={len(lz_files)}, converted={converted_count}, failed={failures}, mapping_updated={replacements}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

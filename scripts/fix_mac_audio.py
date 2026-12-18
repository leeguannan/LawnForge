#!/usr/bin/env python3
"""macOS 音频格式检查与转码脚本。

macOS CoreAudio（AudioDecoder.mm）原生不支持 .ogg 解码，而游戏资源中大量
BGM / 音效为 .ogg。本脚本：

1. 扫描 PlantsVsZombies/Resources/resources/ 下的 *.ogg 文件；
2. 若存在 .ogg，调用 ffmpeg 转为 44.1kHz / 128kbps CBR 的 .mp3；
3. 将 MusicPath.xml 中对应的扩展名映射从 .ogg 改为 .mp3，并同步改为真实存在的文件名。

用法：
    python3 scripts/fix_mac_audio.py            # 执行转码与映射更新
    python3 scripts/fix_mac_audio.py --check    # 仅检查，不修改任何文件
"""

import argparse
import os
import shutil
import subprocess
import sys

ROOT = "PlantsVsZombies/Resources/resources"
MUSIC_PATH_XML = os.path.join(ROOT, "Text", "MusicPath.xml")
AUDIO_EXTENSIONS = (".ogg", ".mp3", ".wav", ".aiff", ".aif", ".m4a")


def find_ogg_files(root):
    found = []
    if not os.path.isdir(root):
        return found
    for dirpath, _dirnames, filenames in os.walk(root):
        for fn in filenames:
            if fn.lower().endswith(".ogg"):
                found.append(os.path.join(dirpath, fn))
    return sorted(found)


def convert_one(ogg_path, bitrate="128k"):
    mp3_path = os.path.splitext(ogg_path)[0] + ".mp3"
    if os.path.exists(mp3_path) and os.path.getmtime(mp3_path) >= os.path.getmtime(ogg_path):
        return mp3_path, False
    cmd = [
        "ffmpeg", "-y", "-loglevel", "error",
        "-i", ogg_path, "-ar", "44100", "-b:a", bitrate,
        mp3_path,
    ]
    subprocess.run(cmd, check=True)
    return mp3_path, True


def rewrite_music_path_xml(music_xml, ogg_paths, dry_run=False):
    """把 MusicPath.xml 中指向 .ogg 的值改为对应 .mp3 文件名。

    该文件是 key=value 形式的简单映射表，按行处理以保留注释与顺序。
    """
    replacements = 0
    if not os.path.exists(music_xml):
        return replacements, False
    with open(music_xml, "r", encoding="utf-8", errors="surrogateescape") as f:
        lines = f.readlines()

    mp3_by_base = {os.path.splitext(os.path.basename(p))[0]: os.path.splitext(os.path.basename(p))[0] + ".mp3"
                   for p in ogg_paths}
    new_lines = []
    for line in lines:
        stripped = line.strip()
        if not stripped or stripped.startswith("<!--") or "=" not in line:
            new_lines.append(line)
            continue
        key, _, value = line.partition("=")
        v = value.strip()
        changed = False
        base, ext = os.path.splitext(v)
        if ext.lower() == ".ogg":
            v = base + ".mp3"
            changed = True
        if v in mp3_by_base or os.path.splitext(v)[0] in mp3_by_base and os.path.splitext(v)[1] == ".mp3":
            if value.strip() != v or changed:
                line = key + "=" + v + "\n"
                replacements += 1
                changed = True
        new_lines.append(line)

    if replacements and not dry_run:
        with open(music_xml, "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
            f.writelines(new_lines)
    return replacements, True


def main(argv=None):
    parser = argparse.ArgumentParser(description="macOS .ogg -> .mp3 转码并同步 MusicPath.xml")
    parser.add_argument("--check", action="store_true", help="仅检查数量，不执行转码/修改")
    parser.add_argument("--bitrate", default="128k", help="输出码率（默认 128k）")
    args = parser.parse_args(argv)

    if not os.path.isdir(ROOT):
        print(f"错误：找不到资源目录 {ROOT!r}，请在仓库根目录执行。", file=sys.stderr)
        return 2

    ogg_files = find_ogg_files(ROOT)
    checked = sum(1 for _d, _s, fns in os.walk(ROOT) for fn in fns if fn.lower().endswith(AUDIO_EXTENSIONS))
    print(f"Audio files under {ROOT}: {checked} (ogg: {len(ogg_files)})")
    if args.check:
        for p in ogg_files:
            print(f"  OGG: {p}")
        return 0

    if not ogg_files:
        print("No .ogg files found; nothing to transcode.")
        return 0

    if shutil.which("ffmpeg") is None:
        print("错误：未找到 ffmpeg，请先安装（brew install ffmpeg）。", file=sys.stderr)
        return 3

    failures = 0
    for p in ogg_files:
        try:
            mp3_path, converted = convert_one(p, args.bitrate)
            print(f"{'converted' if converted else 'up-to-date'}: {p} -> {mp3_path}")
        except subprocess.CalledProcessError as exc:
            failures += 1
            print(f"FAILED: {p}: {exc}", file=sys.stderr)

    replacements, exists = rewrite_music_path_xml(MUSIC_PATH_XML, ogg_files)
    if not exists:
        print(f"WARNING: {MUSIC_PATH_XML} not found; extension mapping unchanged.")
    else:
        print(f"MusicPath.xml: updated {replacements} line(s) referencing .ogg -> .mp3")

    print(f"Done. ogg={len(ogg_files)}, failed={failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

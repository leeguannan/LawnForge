#!/usr/bin/env python3
"""将 PlantsVsZombies/Classes 下的 C/C++ 源码统一为无 BOM 的 UTF-8 + LF 换行。

- 跳过 Classes/Based/vlc/（第三方 VLC 头文件，不随本 PR 改动）。
- 已是合法 UTF-8 的文件仅去除 BOM 并规范换行为 LF；非 UTF-8 的文件按
  GB18030 解码后重新编码为 UTF-8。
- 运行结束后统计 Classes/ 下仍非 UTF-8 的文件数量，必须为 0。
"""

import os
import sys

ROOT = "PlantsVsZombies/Classes"
SOURCE_EXTENSIONS = (".h", ".cpp", ".hpp", ".c")
SKIP_DIR_NAMES = {"vlc"}


def iter_sources(root):
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIR_NAMES)
        for fn in sorted(filenames):
            if fn.endswith(SOURCE_EXTENSIONS):
                yield os.path.join(dirpath, fn)


def main():
    if not os.path.isdir(ROOT):
        print(f"错误：找不到源码目录 {ROOT!r}，请在仓库根目录执行。", file=sys.stderr)
        return 2

    converted = 0
    total = 0
    not_utf8 = []

    for path in iter_sources(ROOT):
        total += 1
        with open(path, "rb") as f:
            raw = f.read()
        if raw.startswith(b"\xef\xbb\xbf"):
            raw = raw[3:]
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError:
            text = raw.decode("gb18030")
            converted += 1
        text = text.replace("\r\n", "\n").replace("\r", "\n")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)

    for path in iter_sources(ROOT):
        with open(path, "rb") as f:
            raw = f.read()
        if raw.startswith(b"\xef\xbb\xbf"):
            not_utf8.append(path)
            continue
        try:
            raw.decode("utf-8")
        except UnicodeDecodeError:
            not_utf8.append(path)

    print(f"Scanned {total} files under {ROOT} (excluding vlc/).")
    print(f"Converted {converted} non-UTF8 files to UTF-8.")
    print(f"Non-UTF8 files remaining: {len(not_utf8)}")
    for path in not_utf8:
        print(f"  NON-UTF8: {path}")
    return 1 if not_utf8 else 0


if __name__ == "__main__":
    sys.exit(main())

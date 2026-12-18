#!/usr/bin/env python3
"""PVZ 资源离线加解密工具（.reanim.compiled 与加密关卡 JSON）。

算法（逐字节半字节编码）：
    解密: plain[j]  = ((cipher[2*j] - 'x') << 4) + ((cipher[2*j+1] - 'z') & 0x0f)
    加密: cipher[2*j]   = ((plain[j] >> 4) & 0x0f) + 'x'
          cipher[2*j+1] = (plain[j] & 0x0f) + 'z'

用法：
    python3 scripts/pvz_crypto.py decrypt INPUT OUTPUT
    python3 scripts/pvz_crypto.py encrypt INPUT OUTPUT
    python3 scripts/pvz_crypto.py info INPUT
"""

import argparse
import sys

HIGH_BASE = ord("x")
LOW_BASE = ord("z")


def decrypt(cipher: bytes) -> bytes:
    if len(cipher) % 2 != 0:
        raise ValueError("密文长度必须为偶数（每 1 字节明文对应 2 字节密文）")
    n = len(cipher) // 2
    plain = bytearray(n)
    for j in range(n):
        hi = (cipher[2 * j] - HIGH_BASE) << 4
        lo = (cipher[2 * j + 1] - LOW_BASE) & 0x0F
        plain[j] = (hi + lo) & 0xFF
    return bytes(plain)


def encrypt(plain: bytes) -> bytes:
    n = len(plain)
    cipher = bytearray(2 * n)
    for j in range(n):
        cipher[2 * j] = ((plain[j] >> 4) & 0x0F) + HIGH_BASE
        cipher[2 * j + 1] = (plain[j] & 0x0F) + LOW_BASE
    return bytes(cipher)


def looks_like_cipher(data: bytes) -> bool:
    """密文字节应全部落在 'x'..'~' 与 'z'..'\\x89' 的合法区间内。"""
    for i in range(0, len(data) - 1, 2):
        if not (HIGH_BASE <= data[i] <= HIGH_BASE + 0x0F):
            return False
        if not (LOW_BASE <= data[i + 1] <= LOW_BASE + 0x0F):
            return False
    return True


def cmd_decrypt(args: argparse.Namespace) -> int:
    with open(args.input, "rb") as f:
        data = f.read()
    try:
        plain = decrypt(data)
    except ValueError as exc:
        print(f"错误：{exc}", file=sys.stderr)
        return 1
    with open(args.output, "wb") as f:
        f.write(plain)
    print(f"decrypted {args.input} -> {args.output} ({len(plain)} bytes)")
    return 0


def cmd_encrypt(args: argparse.Namespace) -> int:
    with open(args.input, "rb") as f:
        plain = f.read()
    cipher = encrypt(plain)
    with open(args.output, "wb") as f:
        f.write(cipher)
    print(f"encrypted {args.input} -> {args.output} ({len(cipher)} bytes)")
    return 0


def cmd_info(args: argparse.Namespace) -> int:
    with open(args.input, "rb") as f:
        data = f.read()
    plain = None
    if looks_like_cipher(data):
        try:
            plain = decrypt(data)
        except ValueError:
            plain = None
    if plain is not None:
        print(f"{args.input}: {len(data)} bytes, looks encrypted -> plaintext {len(plain)} bytes")
        try:
            print("plaintext head:", plain[:200].decode("utf-8"))
        except UnicodeDecodeError:
            print(f"plaintext head (hex): {plain[:32].hex()}")
    else:
        print(f"{args.input}: {len(data)} bytes, looks plaintext")
        try:
            print("head:", data[:200].decode("utf-8"))
        except UnicodeDecodeError:
            print(f"head (hex): {data[:32].hex()}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="PVZ 资源离线加解密工具")
    sub = parser.add_subparsers(dest="command", required=True)

    p_dec = sub.add_parser("decrypt", help="解密 .reanim.compiled / 加密关卡 JSON")
    p_dec.add_argument("input")
    p_dec.add_argument("output")
    p_dec.set_defaults(func=cmd_decrypt)

    p_enc = sub.add_parser("encrypt", help="加密为 .reanim.compiled / 加密关卡 JSON")
    p_enc.add_argument("input")
    p_enc.add_argument("output")
    p_enc.set_defaults(func=cmd_encrypt)

    p_info = sub.add_parser("info", help="识别输入是明文还是密文并预览")
    p_info.add_argument("input")
    p_info.set_defaults(func=cmd_info)
    return parser


def main(argv=None) -> int:
    args = build_parser().parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())

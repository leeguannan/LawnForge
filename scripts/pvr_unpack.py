#!/usr/bin/env python3
"""Convert Cocos2d-x encrypted PVR CCZ files (signature ``CCZp``) into
plain ``CCZ!`` containers that stock ``ZipUtils::inflateCCZBuffer`` can load
without a runtime key.

The original key material is NOT part of this repository. It is supplied at
run time through ``--key`` (four unsigned 32-bit integers, decimal or 0x hex,
in the order passed to ``ZipUtils::setPvrEncryptionKey``):

    python3 scripts/pvr_unpack.py --key k0,k1,k2,k3 [paths...]

Each CCZp file is:
    bytes 0..11   header (``CCZp``, compression_type=0, version=0, checksum BE)
    bytes 12..15  big-endian uncompressed length  (stored as first XXTEA word)
    bytes 16..    zlib stream, first 512 words and then every 64th word
                  XORed with the 1024-word XXTEA keystream

The output keeps the same fields but switches to the plain ``CCZ!`` layout:
    bytes 0..15   ``CCZ!``, compression_type=0, version=2, checksum, length
    bytes 16..    identical zlib stream

Files already starting with ``CCZ!`` are skipped, so running twice is safe.
"""
import argparse
import os
import struct
import sys
import zlib

ENCLEN = 1024
SECURELEN = 512
DISTANCE = 64
DELTA = 0x9E3779B9

MAGIC_PLAIN = b"CCZ!"
MAGIC_ENCRYPTED = b"CCZp"


def parse_key(text):
    parts = [p.strip() for p in text.split(",")]
    if len(parts) != 4:
        raise argparse.ArgumentTypeError("--key expects exactly four comma separated integers")
    out = []
    for p in parts:
        v = int(p, 16) if p.lower().startswith("0x") else int(p, 10)
        if not 0 <= v <= 0xFFFFFFFF:
            raise argparse.ArgumentTypeError("key parts must fit in 32 bits")
        out.append(v)
    if any(v == 0 for v in out[:1]):
        raise argparse.ArgumentTypeError("key part 0 must be non-zero (it enables decryption)")
    return out


def keystream(key_parts):
    """Port of ZipUtils::decodeEncodedPvr key schedule (1024 words)."""
    key = [0] * ENCLEN
    total = 0
    for _ in range(6):
        total = (total + DELTA) & 0xFFFFFFFF
        e = (total >> 2) & 3
        z = key[ENCLEN - 1]
        for p in range(ENCLEN - 1):
            y = key[p + 1]
            mx = ((((z >> 5) ^ ((y << 2) & 0xFFFFFFFF)) +
                   ((y >> 3) ^ ((z << 4) & 0xFFFFFFFF))) ^
                  ((total ^ y) + (key_parts[(p & 3) ^ e] ^ z))) & 0xFFFFFFFF
            key[p] = (key[p] + mx) & 0xFFFFFFFF
            z = key[p]
        y = key[0]
        p = ENCLEN - 1
        mx = ((((z >> 5) ^ ((y << 2) & 0xFFFFFFFF)) +
               ((y >> 3) ^ ((z << 4) & 0xFFFFFFFF))) ^
              ((total ^ y) + (key_parts[(p & 3) ^ e] ^ z))) & 0xFFFFFFFF
        key[p] = (key[p] + mx) & 0xFFFFFFFF
    return key


def decode_words(data, key_parts):
    """XOR each whole 32-bit word of ``data`` with the keystream, mirroring
    decodeEncodedPvr's secure + sparse schedule. Trailing bytes that do not
    fill a word are left untouched (same as ``enclen = (len-12)/4``)."""
    n = len(data) // 4
    keys = keystream(key_parts)
    words = list(struct.unpack_from("<%dI" % n, data, 0))
    b = 0
    i = 0
    while i < n and i < SECURELEN:
        words[i] ^= keys[b]
        b = (b + 1) % ENCLEN
        i += 1
    while i < n:
        words[i] ^= keys[b]
        b = (b + 1) % ENCLEN
        i += DISTANCE
    return struct.pack("<%dI" % n, *words) + data[n * 4:]


def checksum(data):
    cs = 0
    words = min(len(data) // 4, 128)
    for (v,) in struct.iter_unpack("<I", data[:words * 4]):
        cs ^= v
    return cs


def decrypt_file(path, key_parts, dry_run=False):
    """Convert one file. Returns (status, changed_bytes)."""
    with open(path, "rb") as fh:
        buf = fh.read()
    if buf[:4] == MAGIC_PLAIN:
        return "skip-plain", 0
    if buf[:4] != MAGIC_ENCRYPTED:
        return "skip-other", 0
    if len(buf) < 16:
        return "error-truncated", 0
    checksum_expected = struct.unpack_from(">I", buf, 8)[0]
    cipher = buf[12:]
    plain = decode_words(cipher, key_parts)
    got_cs = checksum(plain)
    if got_cs != checksum_expected:
        return "error-checksum", 0
    length = struct.unpack_from(">I", plain, 0)[0]
    stream = plain[4:]
    try:
        dec = zlib.decompress(stream)
    except zlib.error as exc:
        return "error-zlib:%s" % exc, 0
    if len(dec) != length:
        return "error-length", 0
    header = (MAGIC_PLAIN + struct.pack(">HH", 0, 2) +
              struct.pack(">I", checksum_expected) + struct.pack(">I", length))
    out = header + stream
    if not dry_run:
        tmp = path + ".tmp_pvr"
        with open(tmp, "wb") as fh:
            fh.write(out)
        os.replace(tmp, path)
    return "ok", len(out)


def iter_ccz(paths):
    for p in paths:
        if os.path.isdir(p):
            for root, _dirs, files in os.walk(p):
                for name in sorted(files):
                    if name.lower().endswith(".pvr.ccz"):
                        yield os.path.join(root, name)
        else:
            yield p


def iter_encrypted_magic(paths):
    """Some CCZp containers hide behind other extensions (.png cursor icons,
    *.reanim.compiled). Yield every file whose first four bytes are CCZp."""
    for p in paths:
        if os.path.isdir(p):
            for root, _dirs, files in os.walk(p):
                for name in sorted(files):
                    path = os.path.join(root, name)
                    try:
                        with open(path, "rb") as fh:
                            if fh.read(4) == MAGIC_ENCRYPTED:
                                yield path
                    except OSError:
                        continue
        else:
            with open(p, "rb") as fh:
                if fh.read(4) == MAGIC_ENCRYPTED:
                    yield p


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--key", required=True, type=parse_key,
                    help="four key parts k0,k1,k2,k3 (decimal or 0x hex)")
    ap.add_argument("--dry-run", action="store_true", help="verify only, do not rewrite")
    ap.add_argument("--check", action="store_true",
                    help="only report how many files are still CCZp")
    ap.add_argument("paths", nargs="+", help="resource directory or .pvr.ccz files")
    args = ap.parse_args(argv)

    stats = {}
    if args.check:
        for path in iter_ccz(args.paths):
            with open(path, "rb") as fh:
                sig = fh.read(4)
            key = "plain" if sig == MAGIC_PLAIN else ("encrypted" if sig == MAGIC_ENCRYPTED else "other")
            stats[key] = stats.get(key, 0) + 1
        print("PVR CCZ status: " + ", ".join("%s=%d" % kv for kv in sorted(stats.items())))
        return 0

    for path in iter_encrypted_magic(args.paths):
        status, size = decrypt_file(path, args.key, dry_run=args.dry_run)
        stats[status] = stats.get(status, 0) + 1
        if status.startswith("error"):
            print("%s: %s" % (status, path), file=sys.stderr)
    print("PVR CCZ convert: " + ", ".join("%s=%d" % kv for kv in sorted(stats.items())))
    return 1 if any(k.startswith("error") for k in stats) else 0


if __name__ == "__main__":
    sys.exit(main())

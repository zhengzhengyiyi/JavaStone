#!/usr/bin/env python3
"""Pack assets/ + data/ into the JavaStone executable as an embedded payload.

Appends a self-describing container to the end of the binary followed by a
64-byte footer so the runtime can locate it by reading the last bytes of its
own executable:

    [ELF/Mach-O ...][payload][footer]

Payload layout (all integers little-endian):
    magic       8s   "JSADATA1"
    fileCount   u64
    per file:
        pathLen   u16
        usize     u64   (uncompressed size)
        csize     u64   (zlib-deflated size)
        path      pathLen bytes  ("assets/..." or "data/...", '/' separators)
        cdata     csize bytes

Footer layout (exactly 64 bytes at EOF):
    magic       8s   "JSAPAK01"
    offset      u64  (payload start, absolute file offset)
    size        u64  (payload size in bytes)
    stamp       40s  (sha1 hex of all file paths + content hashes)

If the exe already carries a payload (detected via the footer magic), it is
truncated before the new one is appended, so re-running is idempotent.

Usage: pack_javastone_payload.py <exe> <srcdir> [<srcdir> ...]
Each srcdir's basename becomes the top-level entry prefix (assets/, data/).
"""

import hashlib
import os
import struct
import sys
import zlib

PAYLOAD_MAGIC = b"JSADATA1"
FOOTER_MAGIC = b"JSAPAK01"
FOOTER_SIZE = 64


def collect_files(srcdir):
    prefix = os.path.basename(os.path.normpath(srcdir))
    entries = []
    for root, _dirs, files in os.walk(srcdir):
        for name in files:
            full = os.path.join(root, name)
            rel = os.path.relpath(full, srcdir).replace(os.sep, "/")
            entries.append((prefix + "/" + rel, full))
    entries.sort(key=lambda e: e[0])
    return entries


def main():
    if len(sys.argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    exe = sys.argv[1]
    srcdirs = sys.argv[2:]

    all_entries = []
    for d in srcdirs:
        all_entries.extend(collect_files(d))
    if not all_entries:
        sys.stderr.write("pack_javastone_payload: no input files\n")
        return 1

    # Content stamp: sha1 over sorted "path\0sha1(content)\n" lines.
    stamp_lines = []
    payload = bytearray()
    payload += PAYLOAD_MAGIC
    payload += struct.pack("<Q", len(all_entries))

    for arcname, full in all_entries:
        with open(full, "rb") as f:
            raw = f.read()
        file_sha = hashlib.sha1(raw).hexdigest()
        stamp_lines.append(arcname + "\0" + file_sha + "\n")
        comp = zlib.compress(raw, 9)
        path_b = arcname.encode("utf-8")
        payload += struct.pack("<HQQ", len(path_b), len(raw), len(comp))
        payload += path_b
        payload += comp

    stamp = hashlib.sha1("".join(stamp_lines).encode("utf-8")).hexdigest()

    # Read the exe, strip any previous payload, append the new one.
    with open(exe, "r+b") as f:
        f.seek(0, os.SEEK_END)
        end = f.tell()
        # Default: append at EOF. Only truncate when a valid previous
        # footer is found — truncating at 0 would destroy the binary.
        truncate_at = end
        if end >= FOOTER_SIZE:
            f.seek(end - FOOTER_SIZE)
            tail = f.read(FOOTER_SIZE)
            if tail[:8] == FOOTER_MAGIC:
                _magic, off, _size, _stamp = struct.unpack(
                    "<8sQQ40s", tail)
                if off + _size + FOOTER_SIZE == end:
                    truncate_at = off
        f.seek(truncate_at)
        f.truncate()
        payload_offset = f.tell()
        f.write(payload)
        footer = struct.pack(
            "<8sQQ40s", FOOTER_MAGIC, payload_offset, len(payload),
            stamp.encode("ascii"))
        assert len(footer) == FOOTER_SIZE
        f.write(footer)

    total_raw = sum(os.path.getsize(p) for _n, p in all_entries)
    sys.stderr.write(
        "pack_javastone_payload: {} files ({:.1f} MiB raw -> {:.1f} MiB packed), "
        "stamp {}\n".format(
            len(all_entries), total_raw / 1048576.0,
            len(payload) / 1048576.0, stamp[:12]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

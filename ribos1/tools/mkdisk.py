#!/usr/bin/env python3
"""Create an empty RibFS disk image for QEMU: tools/mkdisk.py build/disk.img [MiB]

RibOS only writes to disks that carry the RibFS signature, so a fresh image
has to be "formatted" before files can be saved to it. On first boot RibOS
copies its default files onto the disk."""
import struct
import sys

path = sys.argv[1]
mib = int(sys.argv[2]) if len(sys.argv) > 2 else 512
with open(path, "wb") as f:
    f.truncate(mib * 1024 * 1024)
    # magic, version, entry count, bytes, checksum (FNV-1a of zero bytes)
    f.write(b"RIBFS2\0\0" + struct.pack("<IIII", 2, 0, 0, 2166136261))
print("created %s (%d MiB RibFS disk)" % (path, mib))

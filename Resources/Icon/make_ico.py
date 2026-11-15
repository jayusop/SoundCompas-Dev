# SPDX-License-Identifier: AGPL-3.0-or-later
# Writes a Windows .ico (PNG-compressed entries 16..256 px) from a large PNG, using macOS `sips` for resizing.
# Usage: python3 make_ico.py icon_1024.png out.ico
import os, struct, subprocess, sys, tempfile

src, dst = sys.argv[1], sys.argv[2]
sizes = [16, 24, 32, 48, 64, 128, 256]
entries = []
with tempfile.TemporaryDirectory() as tmp:
    for s in sizes:
        p = os.path.join(tmp, f"{s}.png")
        subprocess.run(["sips", "-z", str(s), str(s), src, "--out", p], check=True, capture_output=True)
        with open(p, "rb") as f:
            entries.append((s, f.read()))

header = struct.pack("<HHH", 0, 1, len(entries))
offset = 6 + 16 * len(entries)
directory, blobs = b"", b""
for s, data in entries:
    directory += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(data), offset + len(blobs))
    blobs += data
with open(dst, "wb") as f:
    f.write(header + directory + blobs)
print(f"wrote {dst} ({len(entries)} sizes)")

#!/usr/bin/env python3
"""Unpack an original AIM installer without running it.

    python3 tools/extract_installer.py INSTALLER FOLDER

AIM 2.x, 4.8 and 5.9 shipped as Wise installers. The files follow the program as raw deflate streams,
each with a CRC-32 behind it and sometimes one zero byte before that. AIM 4.8 and later wrap the whole
installer in a second program. The installer's own script gives each file its name and place, for
example %MAINDIR%\\aim.exe.

Every checksum must match. Files are written to FOLDER/files under their own names, and
FOLDER/manifest.tsv lists where each one belonged. Keep the results in reference/, which Git ignores.
"""
import hashlib
import os
import re
import struct
import sys
import zlib

# A file record in the script: start, end, date, time, size, 20 unused bytes, CRC-32, path.
RECORD = struct.Struct("<IIHHI20xI")


def program_end(data, at=0):
    """Offset just past the last section of a Windows program, or None if there is no program."""
    if data[at:at + 2] != b"MZ" or len(data) < at + 64:
        return None
    pe = at + struct.unpack_from("<I", data, at + 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0" or len(data) < pe + 24:
        return None
    sections, optional = struct.unpack_from("<H12xH", data, pe + 6)
    end = 0
    for i in range(sections):
        header = pe + 24 + optional + 40 * i
        if len(data) < header + 40:
            return None
        size, start = struct.unpack_from("<II", data, header + 16)
        end = max(end, start + size)
    return at + end


def signature_start(data):
    """Offset of a digital signature at the end of the file, or the file's length without one."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    start, size = struct.unpack_from("<II", data, pe + 24 + 96 + 8 * 4)
    return start if size and start + size == len(data) else len(data)


def read_stream(data, at):
    """Return (contents, offset of the next stream), or None if no valid stream starts here."""
    inflate = zlib.decompressobj(-15)
    try:
        contents = inflate.decompress(data[at:])
    except zlib.error:
        return None
    if not inflate.eof:
        return None
    end = len(data) - len(inflate.unused_data)
    for padding in (0, 1):
        trailer = data[end + padding:end + padding + 4]
        if len(trailer) == 4 and struct.unpack("<I", trailer)[0] == zlib.crc32(contents):
            return contents, end + padding + 4
    return None


def read_streams(data):
    """Find the installer program and read everything stored behind it. Also returns what follows."""
    starts = [0] + [m.start() for m in re.finditer(b"MZ", data[:0x4000]) if m.start()]
    for program in starts:
        end = program_end(data, program)
        if end is None:
            continue
        # A short header of varying length comes first.
        for first in range(end, min(end + 512, len(data))):
            streams, at = [], first
            while (found := read_stream(data, at)) is not None:
                streams.append(found[0])
                at = found[1]
            if len(streams) > 3:
                return streams, data[at:]
    raise ValueError("This is not a Wise installer that this tool can read.")


def paths(script, contents):
    """Install paths that the script gives to one stream."""
    found = []
    for match in re.finditer(re.escape(struct.pack("<I", zlib.crc32(contents))) + rb"(%[^\0]{1,250})\0", script):
        record = match.start() - (RECORD.size - 4)
        if record < 0:
            continue
        start, end, _, _, size, _ = RECORD.unpack_from(script, record)
        if size == len(contents) and start < end:
            path = match.group(1).decode("cp1252", "replace")
            if path not in found:
                found.append(path)
    return found


def safe_name(path):
    name = re.sub(r"[^A-Za-z0-9 ._()+-]", "_", path.replace("/", "\\").rsplit("\\", 1)[-1]).strip(" .")
    return name or "unnamed"


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    if program_end(data) is None:
        print("This is not a Windows program.", file=sys.stderr)
        return 1
    streams, rest = read_streams(data[:signature_start(data)])
    if rest.strip(b"\0"):
        print(f"Stopped early: {len(rest)} bytes after the last readable file.", file=sys.stderr)
        return 1
    script = max(streams[:3], key=lambda s: s.count(b"%MAINDIR%"))
    folder = os.path.join(sys.argv[2], "files")
    os.makedirs(folder, exist_ok=True)
    written, rows = {}, []
    for number, contents in enumerate(streams):
        digest = hashlib.sha256(contents).hexdigest()
        for path in paths(script, contents) or [f"(installer part {number})"]:
            name = f"part{number:03d}.bin" if path.startswith("(") else safe_name(path)
            # Two different files can share a name, such as one library per Windows version.
            while written.get(name.lower(), digest) != digest:
                name = f"{number:03d}-{name}"
            if name.lower() not in written:
                with open(os.path.join(folder, name), "wb") as f:
                    f.write(contents)
                written[name.lower()] = digest
            rows.append((path, name, str(len(contents)), digest))
    with open(os.path.join(sys.argv[2], "manifest.tsv"), "w", encoding="utf-8", newline="\n") as f:
        f.write("installed as\tfile\tbytes\tsha256\n")
        f.writelines("\t".join(row) + "\n" for row in rows)
    programs = sum(s[:2] == b"MZ" for s in streams)
    print(f"{len(streams)} streams, {len(written)} files, {programs} of the streams are programs or libraries.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

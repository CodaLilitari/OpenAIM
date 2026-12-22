#!/usr/bin/env python3
"""Check tools/extract_installer.py with a small installer made here. No original files are needed."""
import os
import struct
import subprocess
import sys
import tempfile
import zlib

TOOL = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "extract_installer.py")


def program(size=0x400):
    """The smallest header that names one section, so the reader knows where the program ends."""
    head = bytearray(size)
    head[:2] = b"MZ"
    struct.pack_into("<I", head, 0x3C, 0x40)
    head[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<H12xH", head, 0x46, 1, 224)
    struct.pack_into("<II", head, 0x40 + 24 + 224 + 16, size - 0x200, 0x200)
    return bytes(head)


def stream(contents, padding=0):
    deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
    return deflate.compress(contents) + deflate.flush() + b"\0" * padding + struct.pack("<I", zlib.crc32(contents))


def installer(files):
    packed, script, at = [], b"script\0", 0
    for number, (path, contents) in enumerate(files):
        data = stream(contents, number % 2)  # Every other checksum has the odd zero byte
        packed.append(data)
        script += struct.pack("<IIHHI20xI", at, at + len(data), 1, 2, len(contents), zlib.crc32(contents))
        script += path.encode("cp1252") + b"\0\0"
        at += len(data)
    return program() + b"header" + stream(script) + b"".join(packed) + b"\0" * 9


def run(data, folder):
    source = os.path.join(folder, "setup.exe")
    with open(source, "wb") as f:
        f.write(data)
    out = os.path.join(folder, "out")
    done = subprocess.run([sys.executable, TOOL, source, out], capture_output=True, text=True)
    names = sorted(os.listdir(os.path.join(out, "files"))) if done.returncode == 0 else []
    return done.returncode, names, out


def main():
    files = [
        ("%MAINDIR%\\aim.exe", b"MZ first program" * 50),
        ("%SYS%\\shared.dll", b"one version" * 90),
        ("%WIN%\\Shared.DLL", b"another version" * 90),
        ("%MAINDIR%\\..\\..\\escape.txt", b"stays inside the folder"),
        ("%MAINDIR%\\sound/a:b?.wav", b"odd characters"),
    ]
    with tempfile.TemporaryDirectory() as folder:
        code, names, out = run(installer(files), folder)
        assert code == 0, code
        assert names == ["003-Shared.DLL", "a_b_.wav", "aim.exe", "escape.txt", "part000.bin", "shared.dll"], names
        with open(os.path.join(out, "files", "aim.exe"), "rb") as f:
            assert f.read() == files[0][1]
        with open(os.path.join(out, "manifest.tsv"), encoding="utf-8") as f:
            assert "%SYS%\\shared.dll\tshared.dll\t990\t" in f.read()
    broken = bytearray(installer(files))
    broken[-40] ^= 0xFF  # Damage in the last file must be reported, not skipped
    for bad in (bytes(broken), b"not a program", program() + b"nothing useful"):
        with tempfile.TemporaryDirectory() as folder:
            assert run(bad, folder)[0] != 0
    print("PASS installer unpacker")


if __name__ == "__main__":
    main()

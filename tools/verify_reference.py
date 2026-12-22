#!/usr/bin/env python3
"""Verify unmodified retail AOL Instant Messenger reference archives (AIM 2.x, 4.8.2790, 5.9.3861)."""
import hashlib
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DL = os.path.join(ROOT, "reference", "downloads")
EXT = os.path.join(ROOT, "reference", "extracted")

ARCHIVES = [
    {
        "name": "aim2.exe",
        "era": "AIM 2.x (ROAST legacy OSCAR)",
        "sha1": "cabe9a7af13bedb6b0ba28ac7346de2ee7e08735",
        "sha256": "ee39b3cd1b22b0c613f48af9440b978228b9d15e3c6b388f51497081b04127d7",
        "required": [
            os.path.join("aim-2.x", "files", "aim.exe"),
            os.path.join("aim-2.x", "files", "proto.ocm"),
            os.path.join("aim-2.x", "files", "oscore.dll"),
            os.path.join("aim-2.x", "files", "idlemon.dll"),
        ],
    },
    {
        "name": "Install_AIM_4.8.2790.exe",
        "era": "AIM 4.8.2790 (Classic BUCP / CoolBos)",
        "sha1": "bc17722ae23fb13247c7ee28074f384b6f2ebddd",
        "sha256": "92648075589f5c3f29004070c76532f0f8de5c156592fe182d69c1629dc801fa",
        "required": [
            os.path.join("aim-4.8.2790", "files", "aim.exe"),
            os.path.join("aim-4.8.2790", "files", "proto.ocm"),
            os.path.join("aim-4.8.2790", "files", "CoolBucky.DLL"),
            os.path.join("aim-4.8.2790", "files", "CoolBos.DLL"),
            os.path.join("aim-4.8.2790", "files", "idlemon.dll"),
        ],
    },
    {
        "name": "aim593861.exe",
        "era": "AIM 5.9.3861 (Primary Golden-Era Baseline)",
        "sha1": "f3f55c4be977f44234a017765f9d3a6504743210",
        "sha256": "018438bf22672ee119e864d78f838a538ed067bb76296957a00e0c1080979af1",
        "required": [
            os.path.join("aim-5.9.3861", "files", "aim.exe"),
            os.path.join("aim-5.9.3861", "files", "idlemon.dll"),
            os.path.join("aim-5.9.3861", "files", "proto.ocm"),
            os.path.join("aim-5.9.3861", "files", "CoolBucky.DLL"),
            os.path.join("aim-5.9.3861", "files", "CoolBos.DLL"),
            os.path.join("aim-5.9.3861", "files", "AimCoreSvcs.DLL"),
            os.path.join("aim-5.9.3861", "files", "aimapi.dll"),
        ],
    },
]


def present(path):
    """Windows ignores letter case in file names, and the installers do not agree on it."""
    folder, name = os.path.split(path)
    return os.path.isdir(folder) and name.lower() in {n.lower() for n in os.listdir(folder)}


def main() -> int:
    ok_count = 0
    for item in ARCHIVES:
        p = os.path.join(DL, item["name"])
        if not os.path.isfile(p):
            print(f"[MISSING] {item['name']} ({item['era']})")
            return 1
        data = open(p, "rb").read()
        s1 = hashlib.sha1(data).hexdigest()
        s256 = hashlib.sha256(data).hexdigest()
        if s1 != item["sha1"] or s256 != item["sha256"]:
            print(f"[HASH FAIL] {item['name']}: sha1={s1} sha256={s256}")
            return 2
        missing = [r for r in item["required"] if not present(os.path.join(EXT, r))]
        if missing:
            print(f"[EXTRACT MISSING] {item['name']}: {', '.join(missing)}")
            print("Unpack it first: python3 tools/extract_installer.py reference/downloads/" + item["name"] +
                  " reference/extracted/" + item["required"][0].split(os.sep)[0])
            return 3
        print(f"[PASS] {item['name']:26s} ({len(data):>9,} B) sha256={s256[:16]}...  {len(item['required'])} core modules")
        ok_count += 1
    print(f"ALL {ok_count}/{len(ARCHIVES)} AIM reference archives verified.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

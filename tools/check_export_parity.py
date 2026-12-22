#!/usr/bin/env python3
"""Verify exact ordinal + name PE export-table parity for all rebuilt AIM 5.9.3861 DLLs & OCMs.

    python3 tools/check_export_parity.py [Windows build directory]

Needs pefile and the original files in reference/extracted (see extract_installer.py).
"""
import os
import sys
import pefile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF59 = os.path.join(ROOT, "reference", "extracted", "aim-5.9.3861", "files")
BUILD_DIR = os.path.join(ROOT, "build-win32")

# Rebuilt filename -> retail AIM 5.9.3861 filename
REF_MAP = {
    "idlemon.dll":     "idlemon.dll",
    "chksign.dll":     "chksign.dll",
    "Admin.ocm":       "Admin.ocm",
    "oscmain.ocm":     "oscmain.ocm",
    "stats.ocm":       "stats.ocm",
    "proto.ocm":       "proto.ocm",
    "CoolBucky.DLL":   "CoolBucky.DLL",
    "CoolBos.DLL":     "CoolBos.DLL",
    "CoolPeer.DLL":    "CoolPeer.DLL",
    "CoolSocket.DLL":  "CoolSocket.DLL",
    "CoolHttp.DLL":    "CoolHttp.DLL",
    "CoolSos.DLL":     "CoolSos.DLL",
    "AimCoreSvcs.DLL": "AimCoreSvcs.DLL",
    "AIMToday.dll":    "AIMToday.dll",
    "aimapi.dll":      "aimapi.dll",
}


def main() -> int:
    build = sys.argv[1] if len(sys.argv) > 1 else BUILD_DIR
    # Windows ignores letter case in file names, and the installer does not use the same case throughout.
    originals = {name.lower(): name for name in os.listdir(REF59)} if os.path.isdir(REF59) else {}
    total = 0
    for ours, retail in REF_MAP.items():
        if retail.lower() not in originals:
            print(f"[MISSING] {retail}. Unpack AIM 5.9.3861 with tools/extract_installer.py first.")
            return 1
        ref = pefile.PE(os.path.join(REF59, originals[retail.lower()]), fast_load=False)
        our = pefile.PE(os.path.join(build, ours), fast_load=False)
        ref_exp = sorted((s.ordinal, s.name.decode()) for s in ref.DIRECTORY_ENTRY_EXPORT.symbols)
        our_exp = sorted((s.ordinal, s.name.decode()) for s in our.DIRECTORY_ENTRY_EXPORT.symbols)
        if ref_exp != our_exp:
            print(f"[FAIL] {ours}:\n  REF={ref_exp}\n  OUR={our_exp}")
            return 1
        print(f"[PASS] {ours:16s}: {len(our_exp):2d}/{len(ref_exp):2d} exact ordinal+name exports")
        total += len(our_exp)
    print(f"ALL {len(REF_MAP)} AIM 5.9.3861 DLLs/OCMs verified ({total}/{total} exports match 100%).")
    return 0


if __name__ == "__main__":
    sys.exit(main())

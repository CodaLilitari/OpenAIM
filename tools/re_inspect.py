#!/usr/bin/env python3
"""Disassemble x86 routines in local AIM reference PEs using pefile + Capstone."""
import argparse
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("pe_path")
    ap.add_argument("--va", required=True, help="Virtual address (hex, e.g. 0x1C001000)")
    ap.add_argument("--count", type=int, default=40)
    args = ap.parse_args()

    va = int(args.va, 16)
    pe = pefile.PE(args.pe_path, fast_load=True)
    raw = open(args.pe_path, "rb").read()
    off = pe.get_offset_from_rva(va - pe.OPTIONAL_HEADER.ImageBase)
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    for i, ins in enumerate(md.disasm(raw[off:off + args.count * 12], va)):
        if i >= args.count:
            break
        print(f"0x{ins.address:08X}: {ins.mnemonic:8s} {ins.op_str}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

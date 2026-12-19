# Contributing to OpenAIM

## Standing GUI parity requirement

Every desktop change must move the client toward the documented appearance and behavior of its exact original release. Follow the [GUI acceptance criteria](AGENTS.md) for layout, input, artwork and runtime evidence. Keep original media optional and local. Users must be able to choose their own files in a first-run window, use built-in artwork and change that choice later without a script.

OpenAIM is a clean-room reverse engineering, decompilation, and modernization effort for classic **AOL Instant Messenger (AIM 2.x – 5.9.3861)** and the **OSCAR** protocol (also compatible with OSCAR-era ICQ UINs and revival servers such as `mk6i/open-oscar-server`).

## Clean-Room Rules (Non-Negotiable)
1. **Never commit original AOL binaries, installers, `.wav` sounds (`dooropen.wav`, `imrcv.wav`), Buddy Icons, smileys, or `AIMRES.DLL` copyrighted art/strings.**
2. All unmodified retail installers live strictly under `reference/` (gitignored) and are audited locally via `tools/verify_reference.py`.
3. Every decompiled DLL / `.ocm` export ordinal, name, calling convention, and protocol constant must be grounded in direct PE/Capstone receipts documented in `docs/REVERSE_ENGINEERING.md`.
4. All rebuilt DLLs and `.ocm` modules must maintain **100% exact ordinal + name PE export parity** via `tools/check_export_parity.py`.

## Verification Checklist Before Opening a PR
```bash
# 1. Host unit + live localhost OSCAR TCP loopback tests
cmake -S . -B build-host -GNinja
cmake --build build-host
ctest --test-dir build-host --output-on-failure

# 2. Standalone Win32 x86 cross-build (MinGW-w64)
cmake -S . -B build-win32 -GNinja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-win32

# 3. Local retail reference & PE export parity checks (if reference/ is populated)
python3 tools/verify_reference.py
python3 tools/check_export_parity.py
```

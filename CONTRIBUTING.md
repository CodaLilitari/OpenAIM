# Contributing to OpenAIM

## Standing GUI parity requirement

Every desktop change must move the client toward the documented appearance and behavior of its exact original release. Follow the [GUI acceptance criteria](AGENTS.md) for layout, input, artwork and runtime evidence. Keep original media optional and local. Users must be able to choose their own files in a first-run window, use built-in artwork and change that choice later without a script.

Start with [the handoff note](HANDOFF.md). It says where the work stands.

## Clean-room rules
1. **Never commit original AOL binaries, installers, `.wav` sounds (`dooropen.wav`, `imrcv.wav`), Buddy Icons, smileys, or `AIMRES.DLL` copyrighted art/strings.**
2. All unmodified retail installers live strictly under `reference/` (gitignored) and are audited locally via `tools/verify_reference.py`.
3. Every decompiled DLL / `.ocm` export ordinal, name, calling convention, and protocol constant must be grounded in direct PE/Capstone receipts documented in `docs/REVERSE_ENGINEERING.md`.
4. All rebuilt DLLs and `.ocm` modules must maintain **100% exact ordinal + name PE export parity** via `tools/check_export_parity.py`.

## Say what is true

- Call a library rebuilt only when its functions do the original's work. A matching export table is not enough. [The status table](docs/DECOMP_STATUS.md) defines the words to use.
- A test against our own stand-in server proves that both halves of this repository agree. Claim that something works on AIM servers only after `check_live_server.sh` or `check_desktop.sh` has shown it.
- Look at the windows. The automatic desktop checks once passed while received text was too small and two messages shared a line.

## Before you open a pull request

```bash
cmake -S . -B build-host -GNinja && cmake --build build-host
ctest --test-dir build-host --output-on-failure
tools/check_live_server.sh build-host        # Needs Go and curl. Downloads the server's source once

cmake -S . -B build-win32 -GNinja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-win32 --target all desktop_tests
tools/check_desktop.sh build-win32           # Needs 32-bit Wine and Xvfb on Linux. GitHub runs it on Windows, too

python3 tools/verify_reference.py            # These two need your own original installers
python3 tools/check_export_parity.py
```

Tests must check in every build type. Do not put the call you are testing inside `assert()`, because optimized builds remove it.

Changes to packet reading should also run under the fuzzer: `cmake -S . -B build-fuzz -GNinja -DOPENAIM_FUZZ=ON -DCMAKE_CXX_COMPILER=clang++`, build `fuzz_oscar`, then `build-fuzz/fuzz_oscar -max_total_time=120`.

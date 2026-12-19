# OpenAIM — AOL Instant Messenger Decompilation & Modernization (`2.x` – `5.9.3861`)

[![CI](https://github.com/CodaLilitari/OpenAIM/actions/workflows/ci.yml/badge.svg)](https://github.com/CodaLilitari/OpenAIM/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

Binary-verified clean-room reverse engineering, decompilation, and modernized C/C++ restoration of classic **AOL Instant Messenger (`AIM 5.9.3861`, plus `4.8.2790` & `2.x` lineage)** with a portable **OSCAR (`FLAP`/`SNAC`/`TLV`)** protocol engine ready for [mk6i/open-oscar-server](https://github.com/mk6i/open-oscar-server) and OSCAR-era **ICQ UINs** — ad-free, standalone, and requiring zero binary patching.

## First launch

Open the rebuilt desktop client. Choose **Browse** and **Use selected artwork** to read matching files from your own copy, **Use built-in artwork** to continue without them, or **Decide later**. Revisit **Help → Artwork** to change the next launch or reset the saved choice. No script is required. [See supported files and screenshots](docs/SCREENSHOTS.md).

**For contributors** — [Release-specific GUI parity](AGENTS.md) is a standing requirement. Document the original screen, verify the running client and identify remaining differences.

To keep groups and screen names across restarts, choose **My AIM → Save Buddy List**. Restore the local text file from **My AIM → Load Buddy List**. Mobile entries and their aliases are excluded. See [the per-screen GUI parity checklist](docs/GUI_PARITY.md) for release evidence, tested actions and remaining gaps.

Try [Warn, Block and Unblock](docs/SCREENSHOTS.md#warning-and-blocking-a-buddy) from an instant message. The preview keeps the warning level and block status locally until Sign Off. Nobody receives a warning or a message.

Press **F3** on the Buddy List for [Preferences](docs/SCREENSHOTS.md#preferences). Set a local allow or block list, preview roster fonts, change how Enter and Tab work in IMs, show timestamps or sort room participants. These settings reset at Sign Off.

## Highlights
- **16 standalone Win32 x86 binaries + portable CLI building cleanly** (`aim.exe` + **15 rebuilt AIM 5.9.3861 DLLs & `.ocm` plugins**, statically linked MinGW-w64 runtime + MSVC/CMake).
- **`69/69` exact ordinal + name PE export parity** across all 15 rebuilt DLLs/OCMs (`idlemon.dll`, `chksign.dll`, `Admin.ocm`, `oscmain.ocm`, `stats.ocm`, `proto.ocm`, `CoolBucky.DLL`, `CoolBos.DLL`, `CoolPeer.DLL`, `CoolSocket.DLL`, `CoolHttp.DLL`, `CoolSos.DLL`, `AimCoreSvcs.DLL`, `AIMToday.dll`, `aimapi.dll`), audited continuously by `tools/check_export_parity.py`.
- **100% instruction-verified `idlemon.dll` (`407` bytes `.text`, `7/7` exports):** Every export (`@1 AimIdleShutdown` through `@7 IdleTimeSinceNextToLastInput`) disassembled and verified instruction-for-instruction against retail `0x1C001000..0x1C001194`.
- **Binary-verified OSCAR authentication & wire core:**
  - **BUCP MD5 (`0x0017`):** Verified salt `"AOL Instant Messenger (SM)"` in `CoolBucky.DLL @ 0x401542D8` and `4.8 proto.ocm @ 0x1108809C`.
  - **Legacy `ROAST` XOR (AIM `2.x` & classic ICQ UINs):** Verified 16-byte XOR table `{0xF3, 0x26, 0x81, 0xC4, ...}` in `2.x proto.ocm @ 0x11089120`.
  - **Live multi-server TCP integration tests (`test_oscar`):** Exercises BUCP MD5 Auth -> BOS Cookie Redirect -> Generic Ready -> Rate Limits -> SSI `@AOL Feedbag 1.1` roster sync -> Away Message -> bidirectional HTML ICBM -> Chat Room `0x000E` -> legacy ROAST ICQ UIN login!
- **Classic Win32 desktop.** Open `aim.exe` for the AIM 5.9-style Sign On, grouped Buddy List, instant messages and chat. Sign On opens a local preview. Use the CLI for a configured OSCAR server. [Local artwork and controls](docs/SCREENSHOTS.md) describes how to use a matching copy of `AIMRES.DLL` without installing it.

## Screenshots

These captures show the offline desktop with OpenAIM artwork under Wine 10 on Xvfb. See [the reference notes and test procedure](docs/SCREENSHOTS.md).

| Buddy List, IM and Chat Room | Sign On (default) |
|---|---|
| ![OpenAIM Buddy List, Instant Message, and Chat Room](docs/screenshots/openaim-buddylist-im-chat.png) | ![OpenAIM Sign On Dialog](docs/screenshots/openaim-signon.png) |

![OpenAIM 4-Layer Architecture](docs/screenshots/architecture-graph.png)

## Clean-Room & Legal Policy
- **Zero original AOL binaries, installers, `.wav` sounds, Buddy Icons, smileys, or `AIMRES.DLL` assets are committed to this repository.**
- Unmodified retail installers live strictly under `reference/` (gitignored) and are hash-verified locally via `tools/verify_reference.py`:
  - **AIM `5.9.3861` (Primary Baseline):** `aim593861.exe` (`8,715,352` B, SHA-256 `018438bf22672ee119e864d78f838a538ed067bb76296957a00e0c1080979af1`)
  - **AIM `4.8.2790`:** `Install_AIM_4.8.2790.exe` (`2,848,440` B, SHA-256 `92648075589f5c3f29004070c76532f0f8de5c156592fe182d69c1629dc801fa`)
  - **AIM `2.x`:** `aim2.exe` (`1,552,022` B, SHA-256 `ee39b3cd1b22b0c613f48af9440b978228b9d15e3c6b388f51497081b04127d7`)

## Documentation Index
| Document | Contents |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | 3-layer AIM microkernel + `.ocm` plugin bus + `COOL` (`C:\work\cool-369`) architecture and `2.x`/`4.8`/`5.9` PE inventory |
| [docs/PROTOCOLS.md](docs/PROTOCOLS.md) | Wire-level OSCAR (`FLAP`/`SNAC`/`TLV`), BUCP MD5, legacy ROAST / ICQ UIN, Feedbag, ICBM, Chat `0x000E`, BART, and `aim:` URI spec |
| [docs/REVERSE_ENGINEERING.md](docs/REVERSE_ENGINEERING.md) | Reproducible binary receipts (Wise `RT_RCDATA` wrapper quirk, `idlemon.dll` disassembly, `69/69` exports, PDB paths) |
| [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md) | Desktop captures, reference evidence, local artwork and smoke test |
| [docs/DECOMP_STATUS.md](docs/DECOMP_STATUS.md) | Module-by-module progress and `69/69` export parity ledger |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Clean-room rules, RE workflow, and verification checklist |

## Quick Start

### 1. Build & Run Host OSCAR Unit + Live Multi-Server TCP Tests (Linux / macOS / Windows)
```bash
cmake -S . -B build-host -GNinja
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

### 2. Connect to `mk6i/open-oscar-server` from the Terminal
```bash
./build-host/openaim_cli 127.0.0.1:5190 Vespera yourpassword
# Or legacy ROAST / ICQ UIN login:
./build-host/openaim_cli 127.0.0.1:5190 12345678 yourpassword --roast
```

### 3. Cross-Compile All 16 Standalone Win32 x86 Binaries (Linux via MinGW-w64)
```bash
sudo apt-get install -y cmake ninja-build g++-mingw-w64-i686
cmake -S . -B build-win32 -GNinja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-win32
```

### 4. Local Reference & PE Export Parity Verification (Optional — Requires Local Retail Installers)
```bash
python3 tools/verify_reference.py       # Verifies 3/3 retail AIM Wise installers
python3 tools/check_export_parity.py    # Verifies 69/69 exact ordinal+name exports across 15 DLLs/OCMs
```

## Related Preservation Sister Projects
- **[CodaLilitari/msn-messenger-decomp](https://github.com/CodaLilitari/msn-messenger-decomp)** — Clean-room decompilation & Escargot modernization of MSN Messenger `5.0`–`7.5` & Windows Live Messenger `8.5`–`2012` (`MSNP8`–`MSNP21`).
- **[CodaLilitari/netmeeting-decomp](https://github.com/CodaLilitari/netmeeting-decomp)** — Clean-room decompilation & WDDM modernization of Microsoft NetMeeting `3.01` (`4.4.3399.0`).

## Provenance
Initiated by Richard Andrei Pemberton (`Coda Lilitari`) with binary reverse-engineering, OSCAR implementation, and verification tooling by `Vespera (Antigravity, Google DeepMind)`.

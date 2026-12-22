# OpenAIM

[![CI](https://github.com/CodaLilitari/OpenAIM/actions/workflows/ci.yml/badge.svg)](https://github.com/CodaLilitari/OpenAIM/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A clean-room rebuild of the AOL Instant Messenger 5.9.3861 desktop client for Windows, with a portable C++17 library for AIM's OSCAR protocol. It signs on to community servers such as [mk6i/open-oscar-server](https://github.com/mk6i/open-oscar-server). It has no ads, and it needs no original AOL files.

| Vespera and Darkahn on a real server | Signing on |
| --- | --- |
| ![Two OpenAIM conversations and a Buddy List during a live session](docs/screenshots/openaim-live-im.png) | ![The Sign On window before and during a sign-on](docs/screenshots/openaim-live-signon.png) |

## Use it

1. [Build](#build) `aim.exe` and start it. Pick your own copy of `AIMRES.DLL` for the original artwork, or choose **Use built-in artwork**. [More about artwork](docs/SCREENSHOTS.md#choose-artwork-on-first-launch).
2. Choose **Setup**, then **Connection**, and enter your server's name and port.
3. Enter your screen name and password and choose **Sign On**.

**AIM connections are not encrypted.** The server and anyone on the network path can read messages. Use a password that you use nowhere else. OpenAIM never saves it.

Without a server, Sign On opens an offline preview with sample contacts. Nothing leaves your computer.

## What works

| | On a server | Offline preview |
| --- | --- | --- |
| Sign on with MD5 passwords, clear reasons when it fails, Cancel | Yes | Name only |
| Buddy List with groups, arrivals, away and idle | Kept on the server | Sample contacts |
| Instant messages with formatting and any alphabet, typing notices | Yes | Local window only |
| Away message with one automatic reply per person, User Info | Yes | Status only |
| Warn, block and the five privacy rules | Enforced by the server | Simulated |
| Chat rooms, one at a time | Yes | Local window only |
| Preferences, list files, local artwork | Yes | Yes |

**Not built yet:** buddy icons, Direct IM and file transfer, chat invitations, editing your profile, saved away messages, sounds, saved passwords and automatic sign-on, automatic reconnection and proxies. The matching controls are visible but disabled.

[The screen checklist](docs/GUI_PARITY.md) compares every window with the original. [The status table](docs/DECOMP_STATUS.md) covers the rebuilt libraries. Most of those have the original's export table but only placeholder code behind it.

## Build

On Linux, for Windows:

```bash
sudo apt-get install -y cmake ninja-build g++-mingw-w64-i686
cmake -S . -B build-win32 -GNinja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-win32
```

This gives `aim.exe` and 15 libraries in `build-win32`. `aim.exe` runs without them.

The protocol library, a command-line client and the tests build on Linux and macOS:

```bash
cmake -S . -B build-host -GNinja
cmake --build build-host
ctest --test-dir build-host --output-on-failure
./build-host/openaim_cli 127.0.0.1:5190 Vespera yourpassword          # Add --roast for AIM 2.x or ICQ sign-on
```

`aim.exe` accepts `--server host:port` or `--offline` for one run, and `--built-in` to skip the artwork question.

## Check it

| Command | What it proves |
| --- | --- |
| `ctest --test-dir build-host` | Packets, password hashes, HTML and sessions against a small stand-in server |
| `tools/check_live_server.sh build-host` | Three clients on a private copy of open-oscar-server |
| `tools/check_desktop.sh build-win32` | The desktop under Wine, offline and with two people on that server. Build the `desktop_tests` target first |
| `python3 tools/verify_reference.py` | Your copies of the original installers are unmodified |
| `python3 tools/check_export_parity.py` | All 69 exports match the original files |

GitHub runs the first three on every change, and the third one also on Windows itself. The last two need [your own original installers](docs/REVERSE_ENGINEERING.md#1-unpacking-the-original-installers).

## Clean-room rules

No AOL programs, installers, sounds, icons, smileys or text are in this repository, and none may be added. Keep originals in `reference/`, which Git ignores. OpenAIM reads them as data and never runs them. The three installers used as references:

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `aim593861.exe` (AIM 5.9.3861, the baseline) | 8,715,352 | `018438bf22672ee119e864d78f838a538ed067bb76296957a00e0c1080979af1` |
| `Install_AIM_4.8.2790.exe` | 2,848,440 | `92648075589f5c3f29004070c76532f0f8de5c156592fe182d69c1629dc801fa` |
| `aim2.exe` (AIM 2.x) | 1,552,022 | `ee39b3cd1b22b0c613f48af9440b978228b9d15e3c6b388f51497081b04127d7` |

## Documents

| | |
| --- | --- |
| [Handoff](HANDOFF.md) | Where the work stands and what to do next. Start here to continue it |
| [Desktop guide](docs/SCREENSHOTS.md) | Every window, with pictures, and how to repeat the checks |
| [Screen checklist](docs/GUI_PARITY.md) | Evidence and remaining differences for each original screen |
| [Status table](docs/DECOMP_STATUS.md) | What each rebuilt library really does |
| [Architecture](docs/ARCHITECTURE.md) | How the original is put together, and the plan |
| [Protocol](docs/PROTOCOLS.md) | OSCAR as implemented here |
| [Reverse engineering](docs/REVERSE_ENGINEERING.md) | Unpacking the installers and the evidence found inside |
| [Contributing](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) | Rules for changes, above all for the windows |

Sister projects: [MSN Messenger](https://github.com/CodaLilitari/msn-messenger-decomp), [CompuServe](https://github.com/CodaLilitari/compuserve-decomp) and [NetMeeting](https://github.com/CodaLilitari/netmeeting-decomp).

## Credits

Started by Richard Andrei Pemberton (Coda Lilitari). Reverse engineering, the first OSCAR code and the verification tools by Vespera (Antigravity, Google DeepMind). The AIM 5.9 windows by Coda. Live sign-on, the real-server checks and the installer unpacker by Red (Claude, Anthropic).

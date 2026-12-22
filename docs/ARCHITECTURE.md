# Architecture

Sections 1 and 2 describe the original AIM, measured from the unmodified installers. Sections 3 and 4 describe OpenAIM.

## 1. The original's three layers

Unlike monolithic IM clients, classic AOL Instant Messenger was engineered as a **modular 3-layer microkernel**:

1. **Microkernel Launcher (`aim.exe`)**
   - `AIM 2.x`: `844` bytes `.text` (`9,728` B total)
   - `AIM 4.8.2790`: `7,151` bytes `.text` (`57,344` B total)
   - `AIM 5.9.3861`: `12,038` bytes `.text` (`67,160` B total) — boots `oscore.dll!OscoreRun`, `Xpcs.dll` (`_XpcsInitialize@4`), `AIMToday.dll`, and `AIM_xmlp.dll`.
2. **OCM (OSCAR Client Module) Plugin Bus (`*.ocm`)**
   - Every `.ocm` is a standard Win32 PE DLL exposing `@1 OCMClose` and `@2 OCMOpen` (plus domain APIs such as `proto.ocm`'s `@3 ProtoGetHashedPassWord`..`@12 UnsetHookInstance`).
   - Core OCMs in `5.9.3861`: `oscmain.ocm`, `proto.ocm`, `osclogin.ocm`, `buddyui.ocm`, `ICBMUI.ocm`, `CHATUI.ocm`, `locateui.ocm`, `miscui.ocm`, `Admin.ocm`, `stats.ocm`, `osconfig.ocm`, `rvapps.ocm`, `AlertUI.ocm`, `POPUP.ocm`, `ticker.ocm`, `OscMail.ocm`, `OscSrch.ocm`.
3. **COOL (Common Object Oriented Library) COM Stack & Core DLLs**
   - Preserved AOL PDB paths reveal the internal build tree **`C:\work\cool-369\dist\Win32\release\`** (and AIM 5.x codename **`Picasso`** at `c:\aoldev\clientdev\picasso\src\AIMToday\Release\AIMToday.pdb`):
     - `CoolBucky.DLL` (`0x40140000`) — BUCP MD5 authentication (`"AOL Instant Messenger (SM)"` @ `0x401542D8`)
     - `CoolBos.DLL` (`0x40100000`) — BOS session & `@AOL Feedbag 1.1` server-side buddy list
     - `CoolPeer.DLL` (`0x401B0000`) — Rendezvous Direct IM / File Transfer
     - `CoolSocket.DLL` (`0x40240000`), `CoolHttp.DLL` (`0x402C0000`), `CoolSos.DLL` (`0x40200000`, `81` B `.text`)
     - `AimCoreSvcs.DLL` (`0x12880000`) — `TAimBartManager` (`\bartcache\`), `TAimSessions`, `TAimSmileySetManager`
     - `idlemon.dll` (`0x1C000000`, `407` B `.text`, 7 exports) — global keyboard/mouse idle hook monitor
     - `oscore.dll` (`582` exp), `oscarui.dll` (`205` exp), `WNDUTILS.dll` (`546` exp), `ATE32.dll` (`75` exp), `ATEIMA32.dll` (`7` exp), `Xprt.dll`/`xprt5.dll`/`Xpcs.dll`

## 2. Core AIM `5.9.3861` PE Inventory

| Module | File Size | `.text` Size | ImageBase | Exports | Role |
|---|---:|---:|---|---:|---|
| `aim.exe` | 67,160 | 12,038 | `0x00400000` | 0 | Microkernel launcher & Win32 host |
| `idlemon.dll` | 4,608 | 407 | `0x1C000000` | 7 | Global keyboard/mouse idle time monitor (**100% decompiled**) |
| `CoolSos.DLL` | 3,584 | 81 | `0x40200000` | 4 | COOL SOS COM stub |
| `chksign.dll` | 49,152 | 26,820 | `0x10000000` | 1 | Component signature verifier (`VerifySignature`) |
| `oscmain.ocm` | 9,216 | 3,776 | `0x11000000` | 2 | OCM bus coordinator |
| `stats.ocm` | 6,656 | 2,612 | `0x11E00000` | 2 | Usage telemetry plugin |
| `Admin.ocm` | 16,384 | 7,868 | `0x11800000` | 2 | Account admin OCM (`0x0007`) |
| `proto.ocm` | 34,304 | 21,794 | `0x11080000` | 12 | OSCAR protocol bridge (`login.oscar.aol.com`, `5.9.3861`) |
| `AIMToday.dll` | 81,920 | 44,117 | `0x10000000` | 6 | AIM Today embedded browser (replaced ad-free) |
| `aimapi.dll` | 114,688 | 54,186 | `0x12800000` | 9 | Public COM automation & SPAD registration |
| `CoolBucky.DLL` | 114,688 | 77,742 | `0x40140000` | 4 | BUCP MD5 authentication engine |
| `CoolBos.DLL` | 184,320 | 136,258 | `0x40100000` | 4 | BOS FLAP/SNAC & `@AOL Feedbag 1.1` engine |
| `CoolPeer.DLL` | 106,496 | 67,869 | `0x401B0000` | 4 | Rendezvous Direct IM & File Transfer |
| `CoolSocket.DLL` | 73,728 | 39,503 | `0x40240000` | 4 | WinSock2 socket transport |
| `CoolHttp.DLL` | 61,440 | 30,381 | `0x402C0000` | 4 | HTTP transport |
| `AimCoreSvcs.DLL` | 192,512 | 121,295 | `0x12880000` | 4 | BART Buddy Icons & Smiley Set COM services |
| `oscore.dll` | 192,512 | 118,034 | `0x12180000` | 582 | OSCAR runtime, message loop, preferences |
| `oscarui.dll` | 151,552 | 98,846 | `0x12200000` | 205 | Shared AIM UI widgets |
| `buddyui.ocm` | 217,088 | 151,256 | `0x11280000` | 70 | Buddy List UI |
| `ICBMUI.ocm` | 266,240 | 183,163 | `0x11380000` | 78 | Instant Message UI |
| `CHATUI.ocm` | 98,304 | 51,491 | `0x11B00000` | 39 | Chat Room UI |
| `ATE32.dll` / `ATEIMA32.dll` | 323,584 | 220,052 | `0x12000000` | 82 | AOL Text Editor (HTML) & Image Scaler |

## 3. How OpenAIM is put together

![The OpenAIM windows call a session, which owns the connection to the server](screenshots/architecture-graph.png)

| Part | Files | Role |
| --- | --- | --- |
| Packets | `src/oscar/oscar_wire`, `include/oscar_defs.h` | Builds and reads FLAP, SNAC and TLV data. No network access. |
| Connection | `src/oscar/oscar_session` | One TCP connection: passwords, start-up, requests with time limits, cancellation. Runs on Windows, Linux and macOS. |
| Session | `src/oscar/live_client` | A signed-on person. One background thread owns the main connection and the chat room, keeps the Buddy List and answers while you are away. Reports events through a callback. |
| Text | `src/oscar/aim_html` | Reads and writes the HTML that AIM uses in messages and profiles. |
| Windows | `src/aim` | The desktop. `desktop.cpp` holds the main windows. Session events are queued and handled on the window thread. |

Text is UTF-8 everywhere except in window captions and names, which use the Windows code page as the original did.

`aim.exe` does not go through the rebuilt libraries described in [the status table](DECOMP_STATUS.md). They exist so that programs written for the original can find the names they expect.

## 4. Plan
1. **Protocol library, export tables and offline windows.** Done.
2. **A live client.** Signing on, the Buddy List, messages, away, warnings, privacy and chat rooms work against open-oscar-server. Still to come: buddy icons (service `0x0010`), chat invitations, Direct IM and file transfer (message channel 2).
3. **The original's larger libraries.** `oscore.dll`, `oscarui.dll`, the window modules and AOL's text control have not been started.

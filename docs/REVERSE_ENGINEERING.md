# OpenAIM Reverse Engineering Receipts (`AIM 2.x` / `4.8.2790` / `5.9.3861`)

Every export ordinal, calling convention, PDB path, and protocol secret in OpenAIM was verified directly against unmodified Archive.org retail installers (`tools/verify_reference.py`).

## 1. AOL Wise Installer Wrapper Quirk (`RT_RCDATA #101`)
Retail AIM `4.8.2790`, `5.1.3036`, `5.5.3595`, and `5.9.3861` ship wrapped inside a 512-byte `.text` stub EXE whose `.rsrc` section declares `RT_RCDATA #101` with a nominal size of **`32` bytes** (`MZ\x90\x00...`), while the full inner 32-bit Wise Installation System EXE (`2.8`–`8.7` MB) spans from that resource's file offset to the end of `.rsrc`. Inside the inner Wise EXE overlay (`0x3A00`), all files are stored as sequential raw deflate (`wbits = -15`) streams with 4-byte CRC32 trailers — unpacking cleanly in pure Python (`aim-2.x`: `42` PEs, `aim-4.8.2790`: `69` PEs, `aim-5.9.3861`: `95` PEs).

---

## 2. 100% Instruction-Verified Module: `idlemon.dll` (`5.9.3861`)
- **Retail ImageBase:** `0x1C000000`, `.text` = `407` bytes, `7` exports.
- **Globals (`.data`):**
  - `0x1C003000`: `g_dwPid` (`GetCurrentProcessId()`)
  - `0x1C003004` / `0x1C003008`: `g_lastMouseX` / `g_lastMouseY`
  - `0x1C00300C`: `g_hKeybdHook` (`WH_KEYBOARD == 2`)
  - `0x1C003010`: `g_hMouseHook` (`WH_MOUSE == 7`)
  - `0x1C003014` / `0x1C003018`: `g_dwLastTick` / `g_dwPrevTick` (`GetTickCount()`)
- **Verified Exports:**
  - `@6 IdleTimeSinceLastInput` (`0x1C001000`): `GetTickCount() - g_dwLastTick`
  - `@7 IdleTimeSinceNextToLastInput` (`0x1C00100F`): `GetTickCount() - g_dwPrevTick`
  - `@4 IdleSetEvent` (`0x1C00101E`): shifts `g_dwPrevTick = g_dwLastTick; g_dwLastTick = GetTickCount()`
  - `@2 IdleKeybdHook` (`0x1C001034`, `ret 0xC`): calls `IdleSetEvent()` when `nCode == 0`, chains `CallNextHookEx`
  - `@3 IdleMouseHook` (`0x1C00105E`, `ret 0xC`): compares `MOUSEHOOKSTRUCT::pt` against cached `(x, y)` before firing `IdleSetEvent()`
  - `@5 IdleStartup` (`0x1C0010C7`): installs both global hooks via `GetModuleHandleA("idlemon.dll")` + `GetProcAddress`, initializes ticks, returns `0`
  - `@1 AimIdleShutdown` (`0x1C00114A`): calls `UnhookWindowsHookEx` on both hooks and clears globals

---

## 3. Verified Protocol Secrets & Preserved AOL PDB Paths
- **AIM `2.x` `proto.ocm`** (`0x11080000`): `ROAST` 16-byte XOR table at **`0x11089120`** (`F3 26 81 C4 39 86 DB 92 71 A3 B9 E6 53 7A 95 7C`), `login.oscar.aol.com`.
- **AIM `4.8.2790` `proto.ocm`** (`0x11080000`): BUCP MD5 salt `"AOL Instant Messenger (SM)"` at **`0x1108809C`** (and in `CoolBucky.DLL @ 0x4015A608`).
- **AIM `5.9.3861` `CoolBucky.DLL`** (`0x40140000`): BUCP MD5 salt `"AOL Instant Messenger (SM)"` at **`0x401542D8`**; PDB `C:\work\cool-369\dist\Win32\release\CoolBucky.pdb`.
- **AIM `5.9.3861` `CoolBos.DLL`** (`0x40100000`): `"@AOL Feedbag 1.1"`; PDB `C:\work\cool-369\dist\Win32\release\CoolBos.pdb`.
- **AIM `5.9.3861` `AimCoreSvcs.DLL`** (`0x12880000`): `TAimBartManager`, `TAimSessions`, `TAimSmileySetManager`, `\bartcache\`, `"5.9.3861"`.
- **AIM `5.9.3861` `AIMToday.dll`** (`0x10000000`): PDB `c:\aoldev\clientdev\picasso\src\AIMToday\Release\AIMToday.pdb`.
- **AIM `5.9.3861` `xprt5.dll`** (`0x40000000`): PDB `e:\cm\build\public\cool_win32_4_0_x86\cool\dist\Win32\release\xprt5.pdb`.

---

## 4. Automated Export Parity (`tools/check_export_parity.py` — `69/69`)
All 15 rebuilt AIM 5.9.3861 DLLs & OCMs (`idlemon.dll`, `chksign.dll`, `Admin.ocm`, `oscmain.ocm`, `stats.ocm`, `proto.ocm`, `CoolBucky.DLL`, `CoolBos.DLL`, `CoolPeer.DLL`, `CoolSocket.DLL`, `CoolHttp.DLL`, `CoolSos.DLL`, `AimCoreSvcs.DLL`, `AIMToday.dll`, `aimapi.dll`) are continuously checked against retail PE export directories for 100% ordinal + name identity.

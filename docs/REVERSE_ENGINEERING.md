# Reverse engineering notes

Export numbers, calling conventions and protocol constants come from the unmodified installers, checked with `tools/verify_reference.py`.

## 1. Unpacking the original installers

Put your own copies in `reference/downloads`, then:

```bash
python3 tools/extract_installer.py reference/downloads/aim593861.exe reference/extracted/aim-5.9.3861
python3 tools/extract_installer.py reference/downloads/Install_AIM_4.8.2790.exe reference/extracted/aim-4.8.2790
python3 tools/extract_installer.py reference/downloads/aim2.exe reference/extracted/aim-2.x
python3 tools/verify_reference.py
pip install pefile && python3 tools/check_export_parity.py build-win32
```

The unpacker needs only Python. It never runs the installer, checks every file's checksum and writes a `manifest.tsv` with each file's original place.

| Installer | Stored files | Programs and libraries among them |
| --- | ---: | ---: |
| AIM 2.x | 70 | 43 |
| AIM 4.8.2790 | 117 | 69 |
| AIM 5.9.3861 | 149 | 96 |

**How they are built.** AIM 4.8 and later wrap a Wise installer in a small program. Resource `RT_RCDATA #101` claims to be 32 bytes long but marks where the inner program starts, at file offset `0x1280`. AIM 2.x has no wrapper.

Behind the inner program come a short header and the files, one after another. Each is a raw deflate stream followed by its CRC-32. Sometimes one zero byte sits between them. The first or second stream is the install script. For each file it holds a record: start (4 bytes), end (4), date (2), time (2), size (4), 20 unused bytes, CRC-32 (4), then a path such as `%MAINDIR%\aim.exe`. A digital signature can follow the last file.

---

## 2. `idlemon.dll` (`5.9.3861`), compared function by function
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

## 3. Protocol constants and build paths
- **AIM `2.x` `proto.ocm`** (`0x11080000`): `ROAST` 16-byte XOR table at **`0x11089120`** (`F3 26 81 C4 39 86 DB 92 71 A3 B9 E6 53 7A 95 7C`), `login.oscar.aol.com`.
- **AIM `4.8.2790` `proto.ocm`** (`0x11080000`): BUCP MD5 salt `"AOL Instant Messenger (SM)"` at **`0x1108809C`** (and in `CoolBucky.DLL @ 0x4015A608`).
- **AIM `5.9.3861` `CoolBucky.DLL`** (`0x40140000`): BUCP MD5 salt `"AOL Instant Messenger (SM)"` at **`0x401542D8`**; PDB `C:\work\cool-369\dist\Win32\release\CoolBucky.pdb`.
- **AIM `5.9.3861` `CoolBos.DLL`** (`0x40100000`): `"@AOL Feedbag 1.1"`; PDB `C:\work\cool-369\dist\Win32\release\CoolBos.pdb`.
- **AIM `5.9.3861` `AimCoreSvcs.DLL`** (`0x12880000`): `TAimBartManager`, `TAimSessions`, `TAimSmileySetManager`, `\bartcache\`, `"5.9.3861"`.
- **AIM `5.9.3861` `AIMToday.dll`** (`0x10000000`): PDB `c:\aoldev\clientdev\picasso\src\AIMToday\Release\AIMToday.pdb`.
- **AIM `5.9.3861` `xprt5.dll`** (`0x40000000`): PDB `e:\cm\build\public\cool_win32_4_0_x86\cool\dist\Win32\release\xprt5.pdb`.

---

## 4. Export tables

`tools/check_export_parity.py` compares the 69 names and numbers in the 15 rebuilt libraries with the originals. A match says nothing about the code behind them. See [the status table](DECOMP_STATUS.md).

## 5. Keyboard shortcuts in `AIMRES.DLL`

Accelerator tables and strings of the English 5.9.3861 file:

| Where | Shortcuts |
| --- | --- |
| Messages (table 100, strings 321 to 323) | Ctrl+B, Ctrl+I and Ctrl+U for bold, italic and underline. Alt+O Info. Alt+A Add to Buddy List. F2 Timestamp. |
| Buddy List (table 102) | Alt+O Info, Alt+I Instant Message, Alt+C Chat Invitation, Alt+T Talk, Alt+S List Setup |
| List Setup (table 103) | Alt+B Add Buddy, Alt+M Mobile, Alt+G Group |

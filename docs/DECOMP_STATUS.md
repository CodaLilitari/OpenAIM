# OpenAIM Decompilation Status Ledger (`AIM 5.9.3861` Primary Baseline)

Reference verification: `tools/verify_reference.py` (**3/3 unmodified Archive.org Wise installers verified**: `aim2.exe`, `Install_AIM_4.8.2790.exe`, `aim593861.exe`).
Export parity checker: `tools/check_export_parity.py` (**69/69 exact ordinal+name PE exports across 15 rebuilt DLLs & OCMs**; **16 standalone Win32 x86 binaries** built cleanly).

| Module | Retail `.text` (B) | Exports | Status | Notes |
|---|---:|---:|---|---|
| `idlemon.dll` | 407 | 7/7 | **100% Instruction-Verified** | Exact disassembly (`0x1C001000..0x1C001194`), loaded live by `aim.exe` |
| `CoolSos.DLL` | 81 | 4/4 | **Decompiled & Building** | Exact COM export parity (`@1..@4`) |
| `chksign.dll` | 26,820 | 1/1 | **Decompiled & Building** | Exact parity (`@1 VerifySignature`) |
| `Admin.ocm` | 7,868 | 2/2 | **Decompiled & Building** | Exact OCM parity (`@1 OCMClose`, `@2 OCMOpen`) |
| `oscmain.ocm` | 3,776 | 2/2 | **Decompiled & Building** | Exact OCM parity (`@1 OCMClose`, `@2 OCMOpen`) |
| `stats.ocm` | 2,612 | 2/2 | **Decompiled & Building** | Exact OCM parity (`@1 OCMClose`, `@2 OCMOpen`) |
| `proto.ocm` | 21,794 | 12/12 | **Decompiled & Building** | Exact parity (`@1..@12`), wired to clean-room BUCP MD5 & `OscarSession`, loaded live by `aim.exe` |
| `AIMToday.dll` | 44,117 | 6/6 | **Decompiled & Building** | Exact parity (`@1..@6`), clean ad-free replacement |
| `aimapi.dll` | 54,186 | 9/9 | **Decompiled & Building** | Exact non-1-based parity (`@5..@13`: `HideIcons`..`DllUnregisterServer`) |
| `CoolBucky.DLL` | 77,742 | 4/4 | **Decompiled & Building** | Exact parity (`@1..@4`), BUCP MD5 salt verified @ `0x401542D8` |
| `CoolBos.DLL` | 136,258 | 4/4 | **Decompiled & Building** | Exact parity (`@1..@4`), `@AOL Feedbag 1.1` engine |
| `CoolPeer.DLL` | 67,869 | 4/4 | **Decompiled & Building** | Exact parity (`@1..@4`), Rendezvous Direct IM / File Transfer |
| `CoolSocket.DLL` | 39,503 | 4/4 | **Decompiled & Building** | Exact parity (`@1..@4`) |
| `CoolHttp.DLL` | 30,381 | 4/4 | **Decompiled & Building** | Exact parity (`@1..@4`) |
| `AimCoreSvcs.DLL` | 121,295 | 4/4 | **Decompiled & Building** | Exact parity (`@1..@4`), BART & Smiley services |
| `aim.exe` | 12,038 | 0 | **Interactive Win32 UI and loopback demo** | [AIM 5.9-style local preview](SCREENSHOTS.md) with Sign On, Buddy List, IM and chat. Optional user-supplied artwork. Only `--demo` starts the built-in OSCAR loopback. |
| `openaim_cli` (host) | — | — | **Building** | Portable Linux/macOS/Windows OSCAR CLI (BUCP MD5 + ROAST / ICQ UIN) |
| `oscore.dll` / `oscarui.dll` / `WNDUTILS.dll` | 350,246 | 1,333 | Inventoried | Phase 3 incremental C++ reconstruction |
| `buddyui.ocm` / `ICBMUI.ocm` / `CHATUI.ocm` | 385,910 | 187 | Inventoried | Phase 3 OCM UI parity |
| `ATE32.dll` / `ATEIMA32.dll` | 220,052 | 82 | Inventoried | Phase 3 HTML editor & image scaler |

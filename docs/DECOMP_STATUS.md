# Status of the rebuilt files

Baseline: AIM 5.9.3861, English. Three words describe how far each file has come.

- **Rebuilt**: the code does what the original's instructions do, checked function by function.
- **Partly working**: some functions do real work. The rest are placeholders.
- **Export table only**: the file has the original's names and numbers, so a program can load it. Every function is a placeholder that does nothing useful.

A matching export table is easy to mistake for a finished library. It only proves that the names and numbers match.

## Programs

| File | State | Notes |
| --- | --- | --- |
| `aim.exe` | **Working client** | Signs on to an OSCAR server. [Screen checklist](GUI_PARITY.md). It uses the protocol library directly, not the libraries below. |
| `openaim_cli` | **Working** | Signs on, prints the Buddy List and signs off. MD5 and ROAST passwords. |

## Libraries

| File | Original code (bytes) | Exports | State | What it does here |
| --- | ---: | ---: | --- | --- |
| `idlemon.dll` | 407 | 7/7 | **Rebuilt** | Watches the keyboard and mouse for idle time. All seven functions were compared again with the original's instructions in December 2026. One extra null check is the only difference found. |
| `proto.ocm` | 21,794 | 12/12 | **Partly working** | The password hash is real. `ProtoReqSignon` only records the name. It does not connect. |
| `CoolSos.DLL` | 81 | 4/4 | Export table only | Offers no COM objects |
| `CoolBucky.DLL` | 77,742 | 4/4 | Export table only | Offers no COM objects. The MD5 sign-on it held is in the protocol library. |
| `CoolBos.DLL` | 136,258 | 4/4 | Export table only | Offers no COM objects. Sessions and the Buddy List are in the protocol library. |
| `CoolPeer.DLL` | 67,869 | 4/4 | Export table only | Offers no COM objects. Direct IM and file transfer do not exist yet. |
| `CoolSocket.DLL` | 39,503 | 4/4 | Export table only | Offers no COM objects |
| `CoolHttp.DLL` | 30,381 | 4/4 | Export table only | Offers no COM objects |
| `AimCoreSvcs.DLL` | 121,295 | 4/4 | Export table only | Offers no COM objects. Buddy icons do not exist yet. |
| `aimapi.dll` | 54,186 | 9/9 | Export table only | Creating an API object returns "not implemented" |
| `chksign.dll` | 26,820 | 1/1 | Export table only | `VerifySignature` accepts everything. **Do not rely on it to check a file.** |
| `AIMToday.dll` | 44,117 | 6/6 | Export table only | On purpose. The original opened an advertising page. |
| `Admin.ocm`, `oscmain.ocm`, `stats.ocm` | 14,256 | 6/6 | Export table only | Open and close, nothing else. `stats.ocm` reported usage to AOL and should stay empty. |

`tools/check_export_parity.py` compares all 69 exports with the original files. It last passed on 21 December 2026.

## Not started

| Original files | Code (bytes) | Exports | Role |
| --- | ---: | ---: | --- |
| `oscore.dll`, `oscarui.dll`, `WNDUTILS.dll` | 350,246 | 1,333 | Runtime, shared controls and preferences |
| `buddyui.ocm`, `ICBMUI.ocm`, `CHATUI.ocm` | 385,910 | 187 | Buddy List, message and chat windows |
| `ATE32.dll`, `ATEIMA32.dll` | 220,052 | 82 | AOL's formatted-text control |

The desktop recreates their visible behavior with standard Windows controls.

# The OpenAIM desktop

## Sign On

Launch `aim.exe` or `aim.exe --signon`. Choose a screen name or enter a numeric identifier and press Enter. **Sign On opens an offline preview.** No password is required or saved. The disabled password, Save password and Auto-login controls show where these settings appeared in the original. Setup explains the connection options.

![Sign On with the built-in OpenAIM design](screenshots/openaim-signon.png)

## Buddy List, IM and chat

![OpenAIM showing the buddy tree and two separate conversation windows](screenshots/openaim-buddylist-im-chat.png)

- Expand a group and double-click a buddy, or select the buddy and press Enter. Each person has a separate IM window. The Online tab counts visible people and group members. The fallback roster includes sample online, away and offline contacts.
- List Setup can add a buddy to Buddies or remove the selected contact. Changes last until the application exits. Info displays local contact details. Away changes the local status. My AIM → Sign Off closes conversations and returns to Sign On.
- Use the formatting strip, type a message and press Enter or click Send. Shift+Enter inserts a line break. The link tool inserts an HTTPS prefix or styles selected text. Expressions opens the smiley menu. Warn, Block, Games and Talk are disabled.
- Chat opens the local RetroAIM room with its own transcript and participant list. Neither chat nor IM delivers typed messages to another computer. Closing a conversation discards its local edits.
- `--chat` opens the Buddy List and room directly. `--demo` retains the existing localhost OSCAR exercise and opens the Buddy List and IM. A combined `--signon` starts at the sign-on window after any requested exercise. The CLI remains the configurable OSCAR client.

## Optional local artwork

Use a matching copy of the English AIM 5.9.3861 **AIMRES.DLL** that you already have. Keep it outside the OpenAIM source, build and distribution folders. Pass its absolute local drive path when starting the program.

```powershell
.\aim.exe --aimres "D:\My AIM files\AIMRES.DLL"
```

The switch applies to this run only. OpenAIM reads one file into memory and checks the entire buffer before decoding. It never loads the file as code, starts an installer, writes extracted files, searches for installations or downloads missing art. Help → About OpenAIM reports which artwork is in use. Missing, mismatched or undecodable input selects the built-in artwork. A drive-letter path on a fixed, removable or optical drive is required.

| Source | Expected value |
| --- | --- |
| Size | 1,511,424 bytes |
| SHA-256 | `c3d84c453a75b0cd007ba4a964a29eefce5088917d6a4effec2f02d0ecae43f1` |
| GIFDATA 103 | 190 × 150 sign-on banner, 7,430 bytes at file offset `0x43c50` |
| RT_ICON 6 and 8 | 16 × 16 window icon and 32 × 32 buddy banner badge, at `0x53800` and `0x54050` |

Only these three resources are used. Keep the original file and images derived from it out of commits and packages. Both screenshots here use the original OpenAIM drawings.

## Evidence and limits

The [5.9.3861 Sign On and IM screenshot](https://image.woshipm.com/wp-files/2023/03/r8mDgygf6E9BKLA3mmo9.png) informed the narrow login form, top banner, field order, version line, conversation menus, formatting strip, bottom actions and warning-level placement. The [5.9.3702 Buddy List capture](https://img.buzzfeed.com/buzzfeed-static/static/2025-06/04/17/subbuzz/qq2KoVPW5.png) shows the two tabs and grouped roster. A [Buddy List tutorial illustration](https://image3.slideserve.com/5613640/buddy-list-l.jpg) shows the action row and collapsed groups. These external images are reference links only.

A read-only check of dialog 103 in the 5.9.3861 resource file confirmed a combo box for the screen name and separate password controls. Its stored coordinates differ from the running client in the screenshot. Window dimensions here approximate that capture. Fonts, borders and controls depend on the host. Chat reuses the IM layout. Exact chat geometry, full preferences, account registration, games, file transfer, sound and network sign-on are outside this reconstruction.

## Reproducing the offline checks

Use a separate output directory. The smoke executable controls only its own child process. Run it on a test desktop.

```bash
out="$HOME/openaim-build"
cmake -S . -B "$out" -GNinja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build "$out" --parallel 2
i686-w64-mingw32-g++ -std=c++17 -static tools/desktop_smoke.cpp -o "$out/smoke.exe"
cd "$out"
export WINEPREFIX="$HOME/openaim-test-prefix"
timeout 60s xvfb-run -a wine smoke.exe
```

The MinGW-w64 x86 build passed the offline smoke test under Wine 10 on Xvfb. It checked sign-on, password controls, buddy selection, sending a message, IM resize, separate chat history, Away, Sign Off and exit. The screenshots came from a 752 × 700 virtual desktop using the built-in art. For the second image, open Darkahn, send two messages with the second in blue, open Chat and send one room message. The artwork check separately verified the banner color with the matching input and the clean-room fallback with a same-sized invalid file. The OSCAR network exercise was not run for these captures.

## Architecture

![Four-layer OpenAIM architecture](screenshots/architecture-graph.png)

The [diagram source](diagrams/architecture.dot) is available separately.

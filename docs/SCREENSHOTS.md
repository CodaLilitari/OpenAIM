# The OpenAIM desktop

## Choose artwork on first launch

![OpenAIM artwork chooser on first launch](screenshots/openaim-artwork.png)

Run `aim.exe` to open the artwork chooser.

- **Use built-in artwork** starts with OpenAIM graphics. No original files are required.
- **Use selected artwork** checks the file you browse to or enter in the path field. Choose the English AIM 5.9.3861 `AIMRES.DLL` for the original sign-on banner, two icons and 17 button designs. Leave that file outside the OpenAIM source, build and distribution folders.
- **Decide later** continues with the built-in graphics and leaves the choice open for next time.

With **Remember my choice on this PC** checked, the chooser stores the selected local file path or the built-in choice under `HKCU\Software\CodaLilitari\ClassicClients\Artwork` in the `OpenAIM-5.9.3861` value. It checks the saved file again on each ordinary launch. If the file disappears or fails validation, the chooser asks for a replacement. Use **Help → Artwork** on Sign On or the Buddy List to change the choice. Changes apply at the next launch. Choose **Reset and ask on next launch** to remove the saved preference.

## Sign on to a server

![Connection Preferences opened from Setup](screenshots/openaim-connection.png)

1. On the Sign On window choose **Setup**, then **Connection**.
2. Enter the server's name and port, for example `aim.example.com` and `5190`. You can also type `aim.example.com:5190` in the first field. Choose OK twice.
3. Enter your screen name and password and press Enter. **Cancel** or Escape stops a sign-on at once.

![Sign On with a password, and a second window on the first of three steps](screenshots/openaim-live-signon.png)

Accounts come from whoever runs the server. OpenAIM cannot create one or reset a password.

**Nothing on an AIM connection is encrypted.** Use a password that you use nowhere else.

OpenAIM stores two values under `HKCU\Software\CodaLilitari\ClassicClients\OpenAIM-5.9.3861`: `Server`, and `ScreenName` for the last person who signed on. It never stores a password. **Reset** in Connection Preferences removes the server. Start `aim.exe` with `--server host:port` or `--offline` to choose for one run without changing the saved server.

### While you are signed on

![A formatted conversation seen from both sides, with a typing notice](screenshots/openaim-live-im.png)

- **Your list lives on the server.** Changes in List Setup reach it at once and are there on your next sign-on, from any computer. Loading a saved list file adds or replaces entries on the server too.
- **Messages** keep their formatting. Ctrl+B, Ctrl+I and Ctrl+U set bold, italic and underline. Shift+Enter starts a new line. If someone has signed off, the conversation says that your message was not delivered.
- **Away** asks for a message. `%n` becomes the reader's screen name, `%d` the date and `%t` the time. Each person who writes to you gets it once. A small window counts who wrote. **I'm Back** or closing that window ends it.
- **Info** (Alt+O) shows someone's warning level, time online, away message and profile.
- **Chat** asks for a room name and joins it, or makes it when nobody is there. One room at a time. Close the window to leave.
- **Warn** works only on someone who has sent you a message. The server decides the new level.
- **Privacy** and **Block** are enforced by the server. A blocked person sees you as offline.
- After ten minutes without input, others see you as idle. Switch this or typing notices off under Preferences, Privacy.
- If the connection is lost, or you sign on somewhere else, your conversations stay open. They continue when you sign on again with the same name.

![Darkahn is away. Vespera sees the automatic reply and the User Info window](screenshots/openaim-live-away.png)

## The offline preview

With no server set, choose a screen name or enter a numeric identifier and press Enter. **Sign On opens an offline preview.** No password is needed, and nothing leaves your computer.

![Sign On with the built-in OpenAIM design](screenshots/openaim-signon.png)

The rest of this page describes the preview and the parts that work the same way in both.

## Buddy List, IM and chat

![OpenAIM showing the buddy tree and two separate conversation windows](screenshots/openaim-buddylist-im-chat.png)

- Expand a group and double-click a buddy, or select the buddy and press Enter. Each person has a separate IM window. The Online tab counts visible people and group members. The fallback roster includes sample online, away and offline contacts.
- List Setup edits the local roster. Use My AIM → Save Buddy List to keep a copy after exiting. Info displays local contact details. Away changes the local status. My AIM → Sign Off closes conversations and returns to Sign On.
- Use the formatting strip, type a message and press Enter or click Send. Shift+Enter inserts a line break. The link tool inserts an HTTPS prefix or styles selected text. Expressions opens the smiley menu. Games and Talk are disabled.
- Chat opens the local RetroAIM room with its own transcript and participant list. In the preview neither chat nor IM delivers messages to anyone. Closing a conversation discards its text.
- `--chat` opens the Buddy List and room directly. `--demo` first runs the protocol code against a small stand-in server inside the program, then opens the Buddy List and IM. A combined `--signon` starts at the sign-on window after that. These three options never contact a server.

## Preferences

Press **F3** on the Buddy List or choose **My AIM → Edit Options → Edit Preferences**. The category list switches between four pages. **Apply** updates open windows and keeps the dialog open. **OK** applies and closes. Cancelling with pending changes asks whether to discard them. Applied settings last until Sign Off or exit and stay out of saved Buddy List files.

![Privacy page with Darkahn on the Allow List](screenshots/openaim-privacy.png)

**Privacy** controls who can contact you. In the preview it decides which local conversations can send and warn. Choose everyone, only your buddies, only the Allow List, nobody, or everyone except the Block List. For either named list, choose **Add Name** and enter a screen name. Select a row and choose **Remove** to take it off the list. Spacing and capitalization do not distinguish names. Only the selected rule takes effect. Room messages remain available.

Block and Unblock in an IM or on the Buddy List edit the active list. If the rule depends on roster membership or switching would reactivate a populated list, OpenAIM offers to open Privacy first. No buddy is removed automatically. The offline preview has no presence sharing or server enforcement, so those controls are disabled there.

| Buddy List | IM/Chat/Mobile |
| --- | --- |
| ![Buddy List font preview at eleven points](screenshots/openaim-buddy-font.png) | ![Conversation keyboard, timestamp and participant settings](screenshots/openaim-im-preferences.png) |

**Buddy List** previews the font and size before applying them. **IM/Chat/Mobile** also opens from **File → IM Preferences** or **File → Chat Preferences**. Enable line breaks on Enter to compose a multiline IM, then use Ctrl+Enter or Send. With tab insertion enabled, Ctrl+Tab moves focus. F2 toggles timestamps on new local messages. Alphabetical sorting keeps the selected participant.

## Warning and blocking a buddy

| Send Warning | Block Buddy |
| --- | --- |
| ![Send Warning with the anonymous option checked](screenshots/openaim-warn.png) | ![Block Buddy asks for confirmation with No selected](screenshots/openaim-block.png) |

1. Open an IM. Choose **People → Warn** or click the lightning bolt. The dialog previews the new percentage. Pressing Enter initially cancels. Use **Alt+A** for **Warn anonymously**, then **Alt+W** to confirm.
2. **Block** asks for confirmation. Choosing Yes marks the buddy in the list and disables Warn and Send for that buddy. You can still edit your draft. Enter keeps it in the editor. Other conversations stay usable.
3. Click **Unblock** in the IM or select that buddy in the Buddy List and choose **People → Unblock Buddy**. Confirm to make Send available again. The draft waits for you to send it.

![A blocked contact, the retained unsent draft and a separate chat room](screenshots/openaim-blocked.png)

In the chat room, select a participant for **Warn**, **IM** or **People → Get Info**. Right-click a name to open these actions. Double-click a name or press Enter on the selection to open that person's IM. A warning issued in the room updates the same person's IM and Buddy Info. You cannot warn yourself, a blocked buddy or a numeric ICQ identifier.

**In the preview these are simulations.** A named warning adds ten percentage points. An anonymous warning omits your screen name from the notice and adds three points. The simulated level stops at 100%. There is no server scoring, rate limit or notification. Blocking prevents local direct sends. It does not hide earlier messages or prevent writing to the room. The level and block status survive closing an IM but clear on Sign Off or exit. They never go into saved Buddy List files.

## Editing the Buddy List

![List Setup and Add Buddies with the Friends group selected](screenshots/openaim-add-buddies.png)

1. Open **List Setup** and choose **Group** to create a group. Select a group or a person in that group before adding a contact.
2. **Add Buddy** opens **Add Buddies**. Pick the destination, enter one screen name per line and confirm with OK. **New Group** stages a new group in the same dialog. Cancel discards the whole batch, including staged groups. Duplicate names prevent the entire batch from being added.
3. **Mobile** opens **Specify Mobile Number**. Choose a dialing prefix, enter digits and optionally supply a display name. The number stays in the local roster for the session. No text message is sent. The menu covers six dialing prefixes.
4. **Delete** removes the selected buddy or an empty user-created group after confirmation. **Return to Buddy List** switches to the Online tab.

The layout draws on read-only inspection of English 5.9.3861 dialog resources. Template 327 places a tree above the four actions and a return button. Templates 249 and 341 supply the field order and geometry for group creation and mobile entry. Template 109 uses a group selector, a name list and a New Group button. OpenAIM uses a multiline editor there so names can be entered directly without a server lookup. See [the Win32 templates](../src/aim/roster.rc). The text, batch rules and simulated online state are local implementation choices.

## Keeping a local Buddy List

| My AIM → Save Buddy List | My AIM → Load Buddy List |
| --- | --- |
| ![Save Buddy List](screenshots/openaim-save-list.png) | ![Load Buddy List](screenshots/openaim-load-list.png) |

1. Choose **My AIM → Save Buddy List**. Leave **Buddy screen names** checked to include the names, or clear it to keep just your groups. Choose a private local folder and a new `.txt` name using Browse or enter its full path. Existing files are kept. OpenAIM never saves the list automatically.
2. After restarting, choose **My AIM → Load Buddy List** and open your file. By default, new buddies and groups join the existing list. Matching names keep their current group. Clear **Buddy screen names** to merge just the groups. This also turns off replacement.
3. Choose **Replace the current non-mobile list** only to discard unsaved non-mobile changes. The three standard groups and any groups containing mobile contacts remain available. Open conversations keep their history, even if a buddy leaves the list.

**The file is plain text.** Any personal information entered directly as an ordinary screen name or group name will be visible there. Contacts added through Mobile and their aliases stay out of the file. Conversations, presence, credentials and sign-on settings are excluded.

This version supports OpenAIM's own text files on the same Windows code page. The format has a version and code-page header, group rows, optional buddy rows and a closing marker. Import validates the full file before changing the list. It limits input to 256 KiB and 4,096 rows. Original AIM backup files and saved preferences remain unsupported.

The [screen checklist](GUI_PARITY.md) explains how the new dialogs use original templates 134 and 135. The offline desktop test saved synthetic names, excluded a mobile number and alias, refused an overwrite, restarted and imported the file twice without duplicating names. A truncated list was rejected with the roster intact. The captured run used Alt+S to open List Setup, a mouse click to return to Online, Alt+M then S or L for the dialogs, Escape to cancel and Alt+I to open an IM. File transfer tests used the direct path field rather than the system picker.

## Optional local artwork

The following command selects local art for a single run and bypasses the saved preference.

```powershell
.\aim.exe --aimres "D:\My AIM files\AIMRES.DLL"
```

Use `aim.exe --built-in` to bypass the chooser and saved preference for a single run. The `--demo` and `--chat` modes also bypass the chooser. The `--aimres` option falls back to built-in graphics for missing, mismatched or undecodable input. The Buddy List’s Help → About OpenAIM reports which artwork is active.

OpenAIM checks the entire file buffer before decoding the selected images in memory. It never loads the file as code, starts an installer, writes extracted files, searches for installations or downloads missing art. A drive-letter path on a fixed, removable or optical drive is required.

| Source | Expected value |
| --- | --- |
| Size | 1,511,424 bytes |
| SHA-256 | `c3d84c453a75b0cd007ba4a964a29eefce5088917d6a4effec2f02d0ecae43f1` |
| GIFDATA 103 | 190 × 150 sign-on banner, 7,430 bytes at file offset `0x43c50` |
| RT_ICON 6 and 8 | 16 × 16 window icon and 32 × 32 buddy banner badge, at `0x53800` and `0x54050` |
| RT_BITMAP, Sign On | Sign On 126/132, Setup 127/133, Help 128/134 |
| RT_BITMAP, Buddy List | IM 110/112, Chat 137/192, Info 113/115, Away 260/266, Setup 277/278 |
| RT_BITMAP, List Setup | Add Buddy 101/103, Add Mobile 289/291, Add Group 104/106, Delete 107/109 |
| RT_BITMAP, conversations | Send 148/150, Expressions 338/339, Warn 151, Block 154, Games 303 |

The bitmap pairs identify normal and pressed faces from the English client. The disabled controls reuse their normal image with gray colors. The loader replaces the magenta background with the Windows button color. [The resource map](../src/aim/local_art.cpp) lists the exact file offsets. Keep the original file and images derived from it out of commits and packages. The screenshots here contain no retail artwork.

## Evidence and limits

The [5.9.3861 Sign On and IM screenshot](https://image.woshipm.com/wp-files/2023/03/r8mDgygf6E9BKLA3mmo9.png) informed the narrow login form, top banner, field order, version line, conversation menus, formatting strip, bottom actions and warning-level placement. The [5.9.3702 Buddy List capture](https://img.buzzfeed.com/buzzfeed-static/static/2025-06/04/17/subbuzz/qq2KoVPW5.png) shows the two tabs and grouped roster. A [Buddy List tutorial illustration](https://image3.slideserve.com/5613640/buddy-list-l.jpg) shows the action row and collapsed groups. These external images are reference links only.

A read-only check of dialog 103 in the 5.9.3861 resource file confirmed a combo box for the screen name and separate password controls. Its stored coordinates differ from the running client in the screenshot. Window dimensions here approximate that capture. Fonts, borders and controls depend on the host. Chat reuses the IM layout. Exact chat geometry, full preferences, account registration, games, file transfer and sound are outside this reconstruction so far.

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

The MinGW-w64 x86 build passed the offline smoke test under Wine 10 on Xvfb. It used `--built-in` and checked sign-on, password controls, opening and cancelling the Buddy List artwork dialog, nested group cancellation, duplicate rejection, adding a pair of names, a mobile alias, returning to the Online tab, buddy selection, sending a message, IM resize, separate chat history, Away, Sign Off and exit. The screenshots came from a 752 × 700 virtual desktop using the built-in art. For the conversation image, open Darkahn, send two messages with the second in blue, open Chat and send one room message. The OSCAR network exercise was not run for these captures.

Separate Wine checks used an isolated profile and supplied full paths through the chooser’s text field. The chooser rejected an invalid file of the correct size, accepted the matching file, remembered that selection on relaunch, switched to built-in artwork on the next launch and cleared the preference on request. A separate Wine test of the chooser with a dummy file exercised the Win32 Browse dialog. Cancel returned to the empty field and Open passed the exact local path back to the chooser. An interactive native Windows run remains unverified. An independent check compared position-weighted color sums from the Win32 renderer against the PE bitmap data decoded with Pillow. All 34 normal and pressed samples matched after accounting for the button background. This comparison covered the bitmap renderer, not the disabled-state styling or exact window geometry.

## Repeat every desktop check

```bash
cmake --build build-win32 --target desktop_tests
tools/check_desktop.sh build-win32
```

On Linux the script makes a private Wine profile and a private screen. In Git Bash on Windows it opens many windows and changes OpenAIM's settings, so it starts only with `CI=true`. Use a virtual machine for that. GitHub runs it both ways on every change. These programs run beside `aim.exe`:

| Program | Checks |
| --- | --- |
| `test_rich_text` | Formatting between the text boxes and the messages that are sent |
| `test_art_setup` | The artwork dialog |
| `desktop_smoke` | The offline preview |
| `live_desktop` | Two people on a private open-oscar-server, built and started by [`with_aim_server.sh`](../tools/with_aim_server.sh) |
| `test_oscar`, `test_live_server` | The protocol library as a Windows program, offline and on that server |

Wine 9 needs two precautions that the script takes. It fails to start when the environment holds very long variables. Without a window manager it waits two seconds at every dialog unless `Managed` is `N` in its X11 settings.

### Artwork setup regression test

Build the optional Win32 target `test_art_setup` and run `test_art_setup.exe` on an isolated desktop. It uses a temporary test preference and a simulated source to exercise the real dialog, including deferred setup, one-session use, mismatch handling, saved choices, default focus, cancellation, missing files and reset. It does not open the system picker or verify original image decoding.

## Windows regression results

### Two people on a server

Checked on 22 December 2026 with built-in artwork.

| | Windows 11 Pro, build 26300 | Windows Server 2025 at GitHub |
| --- | --- | --- |
| Desktop | Hidden, 1280 × 720, 96 DPI | The visible one |
| `test_oscar`, `test_rich_text`, `test_art_setup`, `desktop_smoke` | Passed | Passed |
| `test_live_server`, three clients of the library | Passed | Passed |
| `live_desktop`, the whole session of [these checks](GUI_PARITY.md#live-session-evidence) | Passed three times | Passed, now with every change |

Pictures of the session on Windows 11 showed three drawing mistakes, now corrected. The end of a group's bold name was cut off in the Buddy List. The lettering of the banner and the key beside **ScreenName** did not fit the fonts of Windows. On the same desktop a second client changed the name that the first one offered for its next sign-on. That is corrected, too.

**Still open:** a visible screen with high DPI, a person with mouse and keyboard, and a running original beside it. `aim.exe` does not announce support for high DPI, so Windows draws it at 96 DPI and enlarges the picture.

### Earlier tests without a server

The MinGW-w64 x86 tests passed on isolated desktops in Windows 11 Pro build 26300 and Wine 10. Windows reported 96 logical DPI. Run the optional `test_art_setup` target's executable there to check the per-user dialog with simulated files. On Windows the original test binary returned error 740 before launch. Its new MinGW manifest requests the caller's existing privileges (`asInvoker`), and the test passed without elevation.

**AIM 5.9.3861**

The [desktop smoke test](../tools/desktop_smoke.cpp) passed with built-in artwork. It checked Sign On, group and mobile entries, exporting and loading a list across restart, merge, replacement, invalid input, IM resizing, chat, warning and block state, Away and Sign Off. It used a temporary text file and local examples.

Compile `tools/desktop_smoke.cpp` as shown above, place `smoke.exe` beside the rebuilt `aim.exe` and run it from that directory. Its child process now uses the same desktop as the test.

The expanded x86 smoke test also passed on Windows 11 with built-in art. It opened Preferences with F3, checked five privacy rules, applied Block and Unblock across windows, replaced the roster, checked cancellation, font sizing, timestamps and participant ordering, then verified that Sign Off reset the settings.

These checks drive controls with window messages. The gallery still shows Wine.

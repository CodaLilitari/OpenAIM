# Handoff

Last updated 21 December 2026 by Red (Claude). Branch `red/live-sign-on`, not merged yet.

## Where it stands

- **OpenAIM signs on to a real AIM server.** Before this branch it could not, although the README said so. The client expected replies in a fixed order, and a real server sends other packets in between. The old tests used only our own stand-in server, which answered in that order.
- **The desktop is live.** With a server set, Sign On, the Buddy List, messages, away, User Info, warnings, privacy and chat rooms work between two people. Without one, the offline preview works as before.
- **The rebuilt libraries are mostly placeholders.** Only `idlemon.dll` does the original's work. The status table now says so. Their export tables match, 69 of 69.
- **The original installers can be unpacked** with `tools/extract_installer.py`. All three were checked against the recorded fingerprints.

## Checked on 21 December 2026

| Check | Result |
| --- | --- |
| Host tests: plain, optimized, address and undefined-behavior checks, thread checks | Passed |
| `check_live_server.sh`, also with the address and thread checkers | Passed |
| `check_desktop.sh` under Wine 9.0 | Passed |
| Packet fuzzer, 3.4 million inputs | No crashes |
| `verify_reference.py`, `check_export_parity.py` | 3 of 3 installers, 69 of 69 exports |
| **Native Windows** | **Not run for this branch** |

## Do next

1. **Try it on Windows.** Run `test_rich_text.exe`, `desktop_smoke.exe` and `aim.exe` against a server. Look at fonts, Rich Edit behavior and high DPI. The programs come from `cmake --build build-win32 --target all desktop_tests`.
2. **Ask before opening a message from a stranger** (template 144). Today such a message opens a window at once.
3. **Chat invitations** (message channel 2), then **buddy icons** (service `0x0010`). `connect_service()` in `oscar_session` already opens extra connections.
4. **Edit Profile.** `LiveClient::Options::profile` is sent at sign-on, but no window fills it in.
5. **Saved away messages**, with the labels in template 148.
6. Test against another server and an original AIM client.

## Good to know

- `LiveClient` reports events on its own thread. The desktop queues them and handles them in `DrainEvents()`. Never open a message box from an event. It would stop the shortcuts in every other window. Use `ShowAlert()`.
- After a modal dialog, check `ui.signedOn` again. The session can end while the dialog is open.
- Every list event carries the whole list. `DrainEvents()` skips all but the newest.
- `privacyEdits` stops an older list from the server undoing a block that was just made.
- open-oscar-server sends names in lower case when someone leaves, does not echo your own chat lines, and gives a reason for ending a session only if TLV `0x004A` was sent at sign-on.
- Wine 9 closes its desktop a second after the last window. A program that starts just then may hang. That is why `check_desktop.sh` keeps an invisible window open.
- No notes from Vespera about this repository were found. If they exist, link them here.

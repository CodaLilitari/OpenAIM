# AIM 5.9.3861 desktop checklist

[Windows regression results](SCREENSHOTS.md#windows-regression-results) cover the artwork dialog, the offline preview and two people on a server, on Windows 11 and Windows Server 2025. The screenshots use Wine 9 and 10. High DPI and the comparison with a running original are still open.

Use the English release as the baseline. The [screen gallery and test steps](SCREENSHOTS.md) include the reference images, file fingerprint, artwork rules and build commands. The table distinguishes the exercised portion of each screen from outstanding work. A passing row describes one workflow. Exact visual and service parity remain open.

**Live** in the table means tested between two desktops on a private open-oscar-server, under Wine 9 and on Windows, at 96 DPI. [Details](#live-session-evidence).

| Screen | Evidence and exercised behavior | Remaining differences or checks |
| --- | --- | --- |
| Artwork | OpenAIM addition. Choose, defer, remember, change and reset per release. Verified optional local images against a matching English AIMRES.DLL. | Verify Windows picker and saved-choice recovery on native Windows. |
| Sign On | Template 103 plus a 5.9.3861 running screenshot. Tested name entry, Enter, disabled password controls and return from Sign Off. **Live:** password entry, a refused password, an unknown name, the last name remembered, and a second sign-on elsewhere. | Saved passwords and automatic sign-on are disabled. No account creation. Built-in images differ. |
| Sign-on progress | Strings 226 to 228 give the three steps. Template 103 has a Cancel button and two progress lines. **Live:** all three steps, Cancel and Escape, and leaving during a sign-on. | The arrangement of the steps is an approximation. No capture of the original's progress view was available. |
| Connection Preferences | Templates 293 and 294. Tested a server name and port, a refused entry, saving, Reset and the return to the offline preview. | Proxies, automatic configuration, sign-on options and automatic reconnection are visible but disabled. The original opens Connection from the same page. |
| Buddy List | Template 327, menu 103 and adjacent **5.9.3702** capture for the banner, tabs and roster. Tested grouped rows, selection, arrow controls and individual IM windows. **Live:** arrivals, departures and away buddies. The selection returns when a buddy does. | Check exact 5.9.3861 row spacing, toolbar states, menus and presence indicators. No icons for away buddies, no sounds and no "Recent Buddies" group. Idle time is checked in the library but not in a window. |
| List Setup | Template 327 and accelerator table 103. Tested group selection, the four-action row, Alt+B and return to Online. **Live:** the server keeps every change. | Hosted inside the tab. Confirm native docking, focus order and full context menus. Mobile is disabled on a server. |
| New Group | Template 249. Tested creating a group directly and cancelling it as part of Add Buddies. | Test rename and drag operations once implemented. |
| Add Buddies | Template 109. Tested group selection, duplicate handling, adding two names and cancellation. Alt+A in a conversation offers that person's name, as in menu 101. **Live:** a new account is offered a first group. | The editable multiline field replaces the template's prefilled list. No search or invitation services. |
| Specify Mobile Number | Template 341. Tested synthetic local number and alias, both excluded from export. | Six dialing prefixes. No SMS service. |
| Save Buddy List | Menu 103 and template 134. Verified exact groups-only output, groups with screen names, mobile exclusions, restart and refusal to overwrite. | OpenAIM text format only. No original preferences, phone records or account export. |
| Load Buddy List | Menu 103 and template 135. Tested groups-only merge, duplicate-free full merge, replacement retaining a mobile-only group and malformed input rejection during replacement. **Live:** merging and replacing change the list on the server. | Check native Windows rendering and file selection. Retail file compatibility is unverified. |
| User Info | Template 202, strings 295 to 298 and 763. Alt+O opens it. **Live:** warning level, time online, away message and profile, with %n, %d and %t filled in. | Offline it shows the sample contact. Links are shown as text. No directory information. |
| Edit Away Message | Template 148. **Live:** writing a message with formatting. | One message at a time. Labels and "Save for later use" are disabled. |
| Current Away Message | Template 147. **Live:** the message, a count of messages per person, double-click to open a conversation, and I'm Back. | The four options for hiding windows, sounds and notifications are disabled. Closing the window means I'm Back. |
| Instant Message | Menu 101, accelerator table 100 and a 5.9.3861 capture. Tested formatting, Ctrl+B, Ctrl+I and Ctrl+U, Send, keyboard activation, resize and warning-level changes. An open IM kept its transcript and accepted new messages after replacement removed its buddy. **Live:** formatting in seven sizes, Latin and Cyrillic text, line breaks, typing notices, an unreachable buddy, and conversations that continue after signing on again. | Remaining File, People and Insert services, exact toolbar states and buddy icons. The place of the typing notice is an approximation. Messages from strangers open directly. The original asks first (template 144). |
| Send Warning | Template 142 and menu 101. Tested default Cancel, named and anonymous modes, shared percentages, numeric ICQ and self exclusions and Sign Off reset. **Live:** a named warning reaches the other person and both windows show the server's new level. | Offline levels are simulated. The live text is OpenAIM's own. |
| Block and Unblock | Menus 101 and 103. Tested confirmation, cancellation, a retained draft, IM reopen, active Privacy lists and Sign Off reset. **Live:** a blocked person sees you leave and return. | |
| Preferences | Template 291 and menu 103. Tested F3, Edit Options, navigation, Apply, OK and discarding pending changes. | Four categories implemented. Category drawing, ordering and initial page are approximations. |
| Privacy | Template 292. Tested five contact rules, name validation, active list edits, inactive list protection, retained drafts and reset. **Live:** blocking and unblocking, and typing notices off and on. The library check covers all five rules and keeps them across sessions. | No account-class filter or directory lookup. |
| Buddy List preferences | Template 277. Tested preview, font size and row height changes. | Standard tree replaces the custom preview. Docking, event sounds and related service controls remain disabled. |
| IM/Chat/Mobile preferences | Template 288 and menus 101 and 102. Tested IM line breaks, Tab insertion, timestamps, room ordering and selection. | No mobile forwarding, sound settings or incoming network events. |
| Join Room | Template 173. **Live:** a room name with the usual exchange 4. | Instance is disabled. The original reaches this window differently. Chat on the Buddy List sends invitations there. |
| Chat Room | Menu 102 and local room fixture. Tested participant selection, right-click menu, IM, Warn, Send and separate history before and after list replacement. **Live:** arrivals, departures and lines from both sides. Closing the window leaves the room. | Layout reuses IM controls. One room at a time. Full room geometry, Ignore and invitations are missing. |
| Notices | Template 157 is the original's message for service problems. **Live:** refused sign-on, being signed off and being warned. | These windows never wait for an answer, so typing elsewhere continues. The wording is OpenAIM's own. |

## Live session evidence

Read-only inspection of the English AIMRES.DLL gave the window layouts. [The rebuilt templates](../src/aim/session.rc) keep the original control numbers, positions and sizes of 147, 148, 157, 173, 202, 293 and 294. Standard Rich Edit controls replace AOL's own text control. Options without a working feature behind them are visible and disabled.

| Evidence | Used for |
| --- | --- |
| Strings 226, 227, 228 | The three sign-on steps |
| Strings 321, 322, 323 and accelerator tables 100, 102, 103 | [Keyboard shortcuts](REVERSE_ENGINEERING.md#5-keyboard-shortcuts-in-aimresdll) |
| Strings 1098, 1099 | "Has entered text" and "is typing" notices |
| Strings 521, 778, 779 | Automatic replies, and arrivals and departures in a room |
| Strings 526, 628, 629, 630 | Results of a warning |
| String 224 | Ten minutes as the usual idle limit |

[The live desktop check](../tools/live_desktop.cpp) signs two copies of `aim.exe` on to a private [open-oscar-server](https://github.com/mk6i/open-oscar-server) and compares what both people see. It passed 20 times in a row on 21 December 2026 under Wine 9.0 on Ubuntu 24.04, with a 1280 × 900 Xvfb screen at 96 DPI, and the next day [on Windows](SCREENSHOTS.md#two-people-on-a-server). A separate session used real key presses for signing on, Alt+S, Alt+B, Tab, Enter, Shift+Enter, Ctrl+B, Ctrl+U, é and ж. The [captures](SCREENSHOTS.md#sign-on-to-a-server) use built-in artwork on a 752 × 676 screen.

**Still open:** high DPI, screen readers, long Buddy Lists, a slow or unreliable network, and other servers. Every list change redraws the whole tree.

## Preferences evidence

The English AIMRES.DLL identifies **Edit Preferences** as menu 103 command 174 with F3. Menus 101 and 102 include File commands 1103 and 653 and timestamp command 399 with F2. [The rebuilt templates](../src/aim/preferences.rc) follow dialog 291 at 380 × 250 dialog units and 8-point MS Sans Serif. The shell retains the category list (1131), title (1132), initially disabled Apply (264), default OK and Cancel. The 300 × 215 pages follow the original field positions. Privacy uses standard list boxes for the two original custom lists (245 and 247). The separate name prompt adapts dialog 211's geometry. Its connection to Privacy in the original client is unverified.

The [page captures](SCREENSHOTS.md#preferences) use built-in artwork on Wine 10 under Xvfb at 752 × 700 and 96 DPI. Keyboard and mouse checks covered F3, menu access, adding names, changing categories, size preview, multiline IM entry, Tab, Ctrl+Enter, timestamps and participant sorting. The [automated test](../tools/desktop_smoke.cpp) also checks the privacy rules against an open IM after a roster replacement, direct block changes, duplicate names, pending edits and Sign Off. The local session policy and available controls are implementation choices. Native rendering and additional categories remain open.

## Warning and block evidence

Read-only inspection of the English AIMRES.DLL identified these resources. The [guide and captures](SCREENSHOTS.md#warning-and-blocking-a-buddy) show how the local version behaves.

- **Dialog 142** uses 270 × 118 dialog units and 8-point MS Sans Serif. The [native template](../src/aim/roster.rc) follows the recorded positions of the description (384), anonymous checkbox (383), helper text (382), Warn and Cancel. The original Cancel style includes the default push button flag. OpenAIM supplies new explanatory text.
- **Menu 101** lists Info (669, Alt+O), Warn (668) and Block (666) under People. **Menu 103** includes Block Buddy (390) and Unblock Buddy (1011). Strings 505, 526, 529, 550 and 2350 support a percentage indicator, a warning result, block confirmation, refusal to send while blocked and the target in the warning title. Strings 2063 and 2064 describe the ICQ warning restriction. The confirmation uses a Windows message box with No selected. The additional IM Unblock action, blocked row label and session lifetime are local choices.
- **Menu 102** places People after Edit and includes Get Info (491). Strings 704, 705, 711 and 712 support a participant context menu, a warning result and the IM and Warn actions. The exact popup order and button positions are approximations.

Wine 10 on a 752 × 700 Xvfb desktop at 96 DPI exercised Alt+P then W, Enter to cancel, a mouse click on Warn, Alt+A and Alt+W for an anonymous warning, and a mouse click on Block. Enter preserved a blocked draft. Alt+P then K on the selected buddy reopened the confirmation for Unblock. Sending after confirmation worked. A room warning changed the same IM from 3% to 13%. Those increments are local examples. The [smoke test](../tools/desktop_smoke.cpp) also checks that blocking leaves another buddy and the room usable and that Sign Off clears both states.

## Load and save evidence

Static inspection of the local release's menu resource 103 places **Load Buddy List** before **Save Buddy List**, above **Sign Off** under **My AIM**. It also identifies Alt+S for List Setup, Alt+I for instant messaging and Alt+O for buddy information. These commands are wired into the Buddy List.

Dialog 134 measures 243 × 169 dialog units. Dialog 135 measures 243 × 185. Both place action and Cancel buttons in the top right with a configuration checklist at control 358. The latter also has a lower checkbox, 359. [The rebuilt templates](../src/aim/roster.rc) keep those window dimensions and action positions. Native checkboxes, a direct path field and Browse share the original list area. The labels, category choices and merge/replace policy are local design decisions. Neither the resource coordinates nor the toolbar checks prove pixel parity.

The [desktop smoke test](../tools/desktop_smoke.cpp) uses built-in artwork, synthetic contacts and a temporary file across two client processes. It verifies that clearing **Buddy screen names** cancels and disables replacement. A full replacement then removes an extra buddy and group while keeping a mobile-only group and its contact. The test compares a fresh export with the original file. Only the retained group's name appears as a new record. A truncated file is rejected with the list intact.

The [Save](screenshots/openaim-save-list.png) and [Load](screenshots/openaim-load-list.png) captures are from Wine 10 under a private 752 × 700 Xvfb desktop at 96 DPI, using 8-point MS Shell Dlg in both templates. Native Windows rendering, alternate DPI settings and live network behavior remain unverified.

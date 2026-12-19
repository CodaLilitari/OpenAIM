# AIM 5.9.3861 desktop checklist

[Windows regression results](SCREENSHOTS.md#windows-regression-results) cover the per-user artwork dialog and selected AIM 5.9.3861 controls on an isolated Windows 11 desktop. The screenshots use Wine 10. Native rendering and high DPI still require comparison.

Use the English release as the baseline. The [screen gallery and offline test steps](SCREENSHOTS.md) include the reference images, file fingerprint, artwork rules and build commands. The table distinguishes the exercised portion of each screen from outstanding work. A passing row describes one workflow. Exact visual and service parity remain open.

| Screen | Evidence and exercised behavior | Remaining differences or checks |
| --- | --- | --- |
| Artwork | OpenAIM addition. Choose, defer, remember, change and reset per release. Verified optional local images against a matching English AIMRES.DLL. | Verify Windows picker and saved-choice recovery on native Windows. |
| Sign On | Template 103 plus a 5.9.3861 running screenshot. Tested name entry, Enter, disabled password controls and return from Sign Off. | Offline preview only. No login, account creation or password service. Built-in images differ. |
| Buddy List | Template 327, menu 103 and adjacent **5.9.3702** capture for the banner, tabs and roster. Tested grouped rows, selection, arrow controls and individual IM windows. | Check exact 5.9.3861 row spacing, toolbar states, menus and presence indicators. The roster uses local sample status. |
| List Setup | Template 327. Tested group selection, the four-action row and return to Online. | Hosted inside the tab. Confirm native docking, focus order and full context menus. |
| New Group | Template 249. Tested creating a group directly and cancelling it as part of Add Buddies. | Test rename and drag operations once implemented. |
| Add Buddies | Template 109. Tested group selection, duplicate handling, adding two names and cancellation. | The editable multiline field replaces the template's prefilled list. No search or invitation services. |
| Specify Mobile Number | Template 341. Tested synthetic local number and alias, both excluded from export. | Six dialing prefixes. No SMS service. |
| Save Buddy List | Menu 103 and template 134. Verified exact groups-only output, groups with screen names, mobile exclusions, restart and refusal to overwrite. | OpenAIM text format only. No original preferences, phone records or account export. |
| Load Buddy List | Menu 103 and template 135. Tested groups-only merge, duplicate-free full merge, replacement retaining a mobile-only group and malformed input rejection during replacement. | Check native Windows rendering and file selection. Retail file compatibility is unverified. |
| Buddy Info and Away | Alt+O opens the local contact details with warning percentage. Tested Away toggle. | Original profile and Away Message editors remain open. |
| Instant Message | Menu 101 and 5.9.3861 capture. Tested formatting, local Send, keyboard activation, resize and warning-level changes. An open IM kept its transcript and accepted new messages after replacement removed its buddy. | Remaining File, People and Insert services, exact toolbar states, buddy icons and live messaging. |
| Send Warning | Template 142 and menu 101. Tested default Cancel, named and anonymous modes, shared percentages, numeric ICQ and self exclusions and Sign Off reset. | Simulated level changes only. Server scoring, eligibility rules and warning delivery remain unverified. |
| Block and Unblock | Menus 101 and 103. Tested confirmation, cancellation, a retained draft, IM reopen, active Privacy lists and Sign Off reset. | Local direct sends only. No server block list. |
| Preferences | Template 291 and menu 103. Tested F3, Edit Options, navigation, Apply, OK and discarding pending changes. | Three categories implemented. Category drawing, ordering and initial page are approximations. |
| Privacy | Template 292. Tested five contact rules, name validation, active list edits, inactive list protection, retained drafts and reset. | No account-class filter, directory lookup, presence sharing or server policy. |
| Buddy List preferences | Template 277. Tested preview, font size and row height changes. | Standard tree replaces the custom preview. Docking, event sounds and related service controls remain disabled. |
| IM/Chat/Mobile preferences | Template 288 and menus 101 and 102. Tested IM line breaks, Tab insertion, timestamps, room ordering and selection. | No mobile forwarding, sound settings or incoming network events. |
| Chat Room | Menu 102 and local room fixture. Tested participant selection, right-click menu, IM, Warn, Send and separate history before and after list replacement. | Layout reuses IM controls. Full room geometry, Ignore, invitations and live chat remain unverified. |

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

# AIM 5.9.3861 desktop checklist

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
| Buddy Info and Away | Local contact details and status toggle. Away state tested in the desktop smoke test. | Original profile, warning and Away Message editors remain open. |
| Instant Message | Menu 101 and 5.9.3861 capture. Tested formatting, local Send, keyboard activation and resize. An open IM kept its transcript and accepted new messages after replacement removed its buddy. | Remaining File, People and Insert services, exact toolbar states, buddy icons and live messaging. |
| Chat Room | Menu 102 and local room fixture. Tested participant list, Send and separate history before and after list replacement. | Layout reuses IM controls. Full room geometry, invitations and live chat remain unverified. |

## Load and save evidence

Static inspection of the local release's menu resource 103 places **Load Buddy List** before **Save Buddy List**, above **Sign Off** under **My AIM**. It also identifies Alt+S for List Setup, Alt+I for instant messaging and Alt+O for buddy information. These commands are wired into the Buddy List.

Dialog 134 measures 243 × 169 dialog units. Dialog 135 measures 243 × 185. Both place action and Cancel buttons in the top right with a configuration checklist at control 358. The latter also has a lower checkbox, 359. [The rebuilt templates](../src/aim/roster.rc) keep those window dimensions and action positions. Native checkboxes, a direct path field and Browse share the original list area. The labels, category choices and merge/replace policy are local design decisions. Neither the resource coordinates nor the toolbar checks prove pixel parity.

The [desktop smoke test](../tools/desktop_smoke.cpp) uses built-in artwork, synthetic contacts and a temporary file across two client processes. It verifies that clearing **Buddy screen names** cancels and disables replacement. A full replacement then removes an extra buddy and group while keeping a mobile-only group and its contact. The test compares a fresh export with the original file. Only the retained group's name appears as a new record. A truncated file is rejected with the list intact.

The [Save](screenshots/openaim-save-list.png) and [Load](screenshots/openaim-load-list.png) captures are from Wine 10 under a private 752 × 700 Xvfb desktop at 96 DPI, using 8-point MS Shell Dlg in both templates. Native Windows rendering, alternate DPI settings and live network behavior remain unverified.

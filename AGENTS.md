# AIM contributor instructions

## Standing requirement for all GUI work

Restore the original client for the chosen release. Historical visual and interaction parity is an acceptance requirement for every GUI change. A new design, a dashboard or a generic period-style interface cannot replace a documented original screen. Keep engineering demonstrations and diagnostics behind explicit options.

Start with the AIM 5.9.3861 Sign On, Buddy List, IM and Chat windows. Compare the grouped roster, Online and List Setup, status, action buttons, input focus and separate transcripts. Record any borrowed 5.9.3702 geometry. Keep older release designs separate.

### Before editing

1. Identify the release, language, screen, state and expected action. Check existing project evidence and a matching local resource, original manual or period capture. Record the source and its limits. Flag adjacent releases as approximations.
2. Compare client size, control positions, menu order, labels, fonts, artwork, keyboard access, enabled states and behavior. Prefer evidence over invented controls or styling. Keep existing protocol and ABI work intact.
3. Read CONTRIBUTING.md. Use the applicable project GUI notes and screenshot gallery. Check the coda/gui-parity branch when available before duplicating work.

### First launch and artwork

The ordinary graphical launch must offer a native, optional file chooser for supported original artwork. Users must also be able to continue immediately with built-in artwork, defer, remember their choice per release and change or clear it later in the GUI. Do not require Python, a shell command, a developer environment or a script.

Use the matching AIMRES.DLL for 5.9.3861. Keep artwork loading separate from sign-in. Validate the exact version before reading resources. Read only user-selected files and documented companions as data. Never execute vendor code, search personal folders, send files elsewhere or bundle proprietary material, extracted artwork or captures displaying it. Missing and mismatched files must have an understandable recovery path. Keep the standalone build usable without original media.

### Acceptance evidence

- Exercise the affected windows in a running build. Check keyboard and mouse input, resize and at least one relevant state change. Compare under recorded display, font and DPI conditions.
- Test built-in, matching local, missing, mismatched and cancelled artwork selections when changing setup. Check restart and the later change or reset action. Use an isolated test profile.
- Document reference provenance, observed differences, tests and remaining gaps. Keep repository screenshots limited to redistributable artwork. A passing build, protocol test or export match alone cannot establish GUI parity.
- Keep full parity open until each claimed screen and interaction has evidence. Mark unimplemented commands and unavailable services honestly.

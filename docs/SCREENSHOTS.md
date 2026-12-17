# OpenAIM Screenshots & Visual Gallery

All screenshots below are **live captures of our clean-room rebuilt Win32 x86 `aim.exe`** (compiled with `i686-w64-mingw32-g++`, statically linked runtime) executed natively under Wine 10 (`wine64 explorer /desktop=...`) on a headless Xvfb display (`ffmpeg -f x11grab -draw_mouse 0`). Zero original AOL binaries, icons, sounds, or banner ads are used.

---

## 1. Buddy List, Live OSCAR IM & Chat Room (`aim.exe --demo --chat`)

![OpenAIM Buddy List, Instant Message, and Chat Room](screenshots/openaim-buddylist-im-chat.png)

**What is running live in this screenshot:**
- `aim.exe` dynamically loads our rebuilt **`idlemon.dll`** (`7/7` exports — calling `IdleStartup` and `IdleTimeSinceLastInput`) and **`proto.ocm`** (`12/12` exports — calling `OCMOpen` and `ProtoGetHashedPassWord`).
- `--demo` spins up real localhost WinSock2 OSCAR Auth + BOS servers and completes a live **BUCP MD5 (`0x0017`) -> BOS Cookie Redirect -> Generic Ready -> SSI `@AOL Feedbag 1.1` -> Away Message -> bidirectional HTML ICBM (`0x0004`)** exchange!
- `--chat` opens **`Chat Room: RetroAIM (OSCAR 0x000E)`** seeded via live `SNAC 0x000E` wire encode/decode alongside the `People Here` roster.

---

## 2. Classic Sign On Dialog (`aim.exe --signon`, `open-oscar-server` Ready)

![OpenAIM Sign On Dialog](screenshots/openaim-signon.png)

- Configurable `OSCAR Server` (`127.0.0.1:5190` default for `mk6i/open-oscar-server`, supporting both AIM Screen Names and ICQ UINs with zero binary patching).

---

## 3. Clean-Room 4-Layer Architecture

![OpenAIM 4-Layer Architecture](screenshots/architecture-graph.png)

Generated reproducibly from [diagrams/architecture.dot](diagrams/architecture.dot).

---

## Reproducing Captures Locally (Linux + Wine 10 + Xvfb)

```bash
cmake -S . -B build-win32 -GNinja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
cmake --build build-win32

Xvfb :94 -screen 0 820x642x24 -ac -noreset &
(cd build-win32 && DISPLAY=:94 WINEDEBUG=-all wine64 explorer /desktop=Win32,820x642 aim.exe --demo --chat) &
sleep 4
ffmpeg -y -f x11grab -draw_mouse 0 -video_size 820x642 -i :94 -vframes 1 docs/screenshots/openaim-buddylist-im-chat.png

dot -Tpng -Gdpi=150 docs/diagrams/architecture.dot -o docs/screenshots/architecture-graph.png
```

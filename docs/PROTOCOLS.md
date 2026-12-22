# OSCAR as OpenAIM speaks it

Password constants come from the original files ([notes](REVERSE_ENGINEERING.md#3-protocol-constants-and-build-paths)). Packet layouts are tested in `tests/test_oscar.cpp` and in use against open-oscar-server in `tests/test_live_server.cpp`. No original AIM client has been tested against this code.

---

## 1. FLAP Framing Layer (Big-Endian, 6-Byte Header)

Every TCP packet exchanged with an OSCAR Auth, BOS, Chat, or BART server is wrapped in a FLAP frame:
```
+------+---------+---------------+---------------+-------------------+
| 0x2A | Channel | Sequence (u16)| Length (u16)  | Payload (Length B)|
+------+---------+---------------+---------------+-------------------+
```
- **Channels:** `0x01` Signon, `0x02` SNAC Data, `0x03` Error, `0x04` Signoff/Redirect, `0x05` Keep-Alive.

---

## 2. SNAC Header (Big-Endian, 10-Byte Header inside FLAP Channel `0x02`)

```
+--------------+--------------+-------------+-----------------+------------------+
| Family (u16) | Subtype (u16)| Flags (u16) | RequestID (u32) | Payload / TLVs   |
+--------------+--------------+-------------+-----------------+------------------+
```
- When `Flags & 0x8000` is set, a `uint16_t` length-prefixed sub-header precedes the SNAC payload.
- **TLV (Tag-Length-Value):** `uint16_t tag`, `uint16_t len`, `uint8_t value[len]` (big-endian).

---

## 3. Authentication: BUCP MD5 (`0x0017`) & Legacy ROAST (`FLAP Ch1`)

### A. BUCP MD5 Authentication (AIM `4.8`–`5.9.3861` / `open-oscar-server`)
1. Server sends FLAP Ch1 hello (`00 00 00 01`); client echoes FLAP Ch1 hello.
2. Client sends `SNAC 0x0017 / 0x0006` (`TLV 0x0001` = Screen Name).
3. Server replies `SNAC 0x0017 / 0x0007` with `len16_str(authKey)`.
4. Client computes the 16-byte MD5 digest verified in **`CoolBucky.DLL @ 0x401542D8`**:
   - AIM `5.9+` double-MD5: `MD5(authKey || MD5(password) || "AOL Instant Messenger (SM)")`
   - AIM `4.x`/`5.x` classic: `MD5(authKey || password || "AOL Instant Messenger (SM)")`
5. Client sends `SNAC 0x0017 / 0x0002` with `TLV 0x0001` (Screen Name), `TLV 0x0025` (16-byte MD5 digest), `TLV 0x0003` (`"AOL Instant Messenger, version 5.9.3861/WIN32"`), `TLV 0x0016` (`0x0109`), major/minor/point/build (`5.9.0.3861`).
6. Server replies `SNAC 0x0017 / 0x0003` with `TLV 0x0005` (`bosHost:bosPort`) and `TLV 0x0006` (opaque `authCookie`).

### B. Legacy ROAST XOR Login (AIM `2.x` & Classic ICQ UIN over OSCAR)
Verified in **`AIM 2.x proto.ocm @ 0x11089120`**:
- 16-byte XOR table: `F3 26 81 C4 39 86 DB 92 71 A3 B9 E6 53 7A 95 7C`.
- Client sends `FLAP Ch1` containing `0x00000001`, `TLV 0x0001` (Screen Name or numeric ICQ UIN), and `TLV 0x0002` (`password[i] ^ kRoastXorTable[i % 16]`).
- Server replies on `FLAP Ch4` with `TLV 0x0005` (BOS host:port) and `TLV 0x0006` (`authCookie`).

---

## 4. A session, in order

1. **Password server.** The steps in section 3 return an address and a one-time cookie.
2. **Main server.** Connect there and send the cookie. The server answers `0x0001/0x0003` with its services.
3. Send versions (`0x0001/0x0017`), then ask for and accept the rate limits (`0x0006` to `0x0008`).
4. Ask for the Buddy List (`0x0013/0x0004`) and switch it on (`0x0007`).
5. Allow long messages and typing notices (`0x0004/0x0002`), then send Client Ready (`0x0001/0x0002`).

**A server may send other packets at any time**, for example a welcome (`0x0001/0x0013`) between any two of these steps. Match replies by request number and type, and keep the rest for later. Earlier versions of OpenAIM expected replies in a fixed order and could not sign on to a real server.

A second sign-on with the same name ends the first session. The server explains why only if the client sent TLV `0x004A` in its password packet. OpenAIM sends the value 3.

## 5. Services

| Service | Used for | Notes |
| --- | --- | --- |
| `0x0002` Locate | Profile and away message (`0x0004`), User Info (`0x0005`, `0x0006`) | An away message with no text means back |
| `0x0003` Buddy | Arrivals (`0x000B`) and departures (`0x000C`) | Carries away flag, idle minutes and warning level. Departures may give the name in lower case |
| `0x0004` Messages | Send `0x0006`, receive `0x0007`, warn `0x0008`, typing `0x0014` | TLV `0x0004` marks an automatic reply. Never answer one automatically |
| `0x000D` Chat navigation | Find or make a room (`0x0008`) | Its own connection, asked for with `0x0001/0x0004` |
| `0x000E` Chat | People `0x0003` and `0x0004`, send `0x0005`, receive `0x0006` | One connection per room. The server does not echo your own lines |
| `0x0013` Feedbag | The Buddy List and privacy: insert `0x0008`, update `0x0009`, delete `0x000A`, status `0x000E`, group changes between `0x0011` and `0x0012` | Item types: 0 buddy, 1 group, 2 allow, 3 block, 4 privacy rule. TLV `0x00C8` holds the order |
| `0x0010` Buddy icons | Not used yet | |

**Text.** Each message names its own character set: 0 for ASCII, 2 for UTF-16 (big-endian) and 3 for Latin-1. OpenAIM uses UTF-8 inside and picks the smallest set that fits. The body is a small HTML dialect handled by `src/oscar/aim_html.cpp`.

**Limits.** open-oscar-server accepts messages up to 8,000 bytes with their formatting. It accepts a warning only for someone who has sent you a message.

**Security.** Nothing is encrypted. The MD5 sign-on hides the password itself, but a recorded sign-on can be attacked offline. ROAST can be reversed by anyone, so use `--roast` only with a server that needs it.

## 6. `aim:` links

`parse_aim_uri` reads `aim:goim?screenname=<name>&message=<text>`, `aim:gochat?roomname=<room>` and `aim:addbuddy?screenname=<name>`. The desktop does not register itself for these links yet. Screen names are compared without regard to case and spaces.

# OpenAIM Wire Protocol Specification (`OSCAR` — `FLAP` / `SNAC` / `TLV`)

All framing, authentication constants, SNAC families, and TLV layouts below are verified directly against unmodified retail AIM `2.x` / `4.8.2790` / `5.9.3861` binaries and tested end-to-end in `tests/test_oscar.cpp`.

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

## 4. BOS Session, SSI Feedbag, ICBM, Chat & BART

| Family | Key Subtypes | Function |
|---|---|---|
| `0x0001` Generic | `0x0003` Server Ready -> `0x0017`/`0x0018` Versions -> `0x0006`/`0x0007`/`0x0008` Rate Limits -> `0x0002` Client Ready | Core BOS bootstrap |
| `0x0002` Locate | `0x0004` SetUserInfo (`TLV 0x0002` Profile HTML, `TLV 0x0004` Away HTML, `TLV 0x0005` Capability UUIDs) | Profiles, Away Messages, Capabilities |
| `0x0003` Buddy | `0x000B` Oncoming, `0x000C` Offgoing | Real-time Buddy List presence |
| `0x0004` ICBM | `0x0006` Send IM, `0x0007` Recv IM (`TLV 0x0002` fragments `0x0501` + `0x0101`), `0x0008` Warn, `0x0014` Typing | Channel 1 HTML IM, Channel 2 Rendezvous, Typing |
| `0x000E` Chat | `0x0003` Joined, `0x0004` Left, `0x0005` Send Chat, `0x0006` Recv Chat (`TLV 0x0005` -> `0x0001`) | Multi-user AIM Chat Rooms |
| `0x0010` BART | `0x0002` Upload, `0x0004`/`0x0005` Download | Buddy Icons (`\bartcache\`) |
| `0x0013` Feedbag | `0x0004` Roster Query -> `0x0006` Roster Reply (`type 0=Buddy, 1=Group, 2=Permit, 3=Deny`) -> `0x0007` Activate | Server-side Buddy List (`@AOL Feedbag 1.1`) |

---

## 5. `aim:` URI Handler (`src/oscar/oscar_wire.cpp`)
Supports `aim:goim?screenname=<sn>&message=<urlenc>`, `aim:gochat?roomname=<room>`, and `aim:addbuddy?screenname=<sn>`, alongside canonical OSCAR screen name normalization (case-insensitive, spaces stripped).

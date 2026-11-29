# Portable BT Peer Link Protocol (`v2`)

[`main/bt_link_proto.h`](../main/bt_link_proto.h) defines a board-agnostic, pure-C99 binary packet format shared across:

- **ESP32-C3 (`aio-reliquary`)** via NimBLE GATT / BLE advertisements
- **RP2350 (`arp-requiem`)** or other ported hardware via external BLE/UART co-processor or Web Bluetooth relay
- **Host relays (`host/`)** for cross-board multiplayer lobbies

## Frame Layout (Little-Endian)

| Offset | Size | Field | Notes |
| --- | --- | --- | --- |
| `0` | 2 | Magic | `'R', 'L'` (`0x52, 0x4C`) |
| `2` | 1 | Version | `2` (`BT_LINK_PROTO_VER`) |
| `3` | 1 | Message Type | `bt_link_msg_type_t` |
| `4` | 1 | Sequence | Wrapping packet sequence `0..255` |
| `5` | 1 | Flags | Reliability / board capability bits |
| `6` | 2 | Payload Length | `0..128` bytes |
| `8` | `N` | Payload | Type-specific struct (`HELLO`, `PVP_ACTION`, `PVE_BOSS_SYNC`, ...) |
| `8+N` | 2 | CRC-16 | CRC-16/CCITT-FALSE over bytes `0..(7+N)` |

## Message Types

- `0x01 BEACON`: Passive discovery payload advertising active character ID, mood, and trust.
- `0x02 HELLO`: Exchanges `board_type` (`ESP32C3`, `RP2350`, `HOST`), `char_numeric_id`, `mood_id`, combat base stats (`max_hp`, `atk`, `def`), and owner `handle`.
- `0x03..0x05 PROFILE_XCHG / LOBBY_*`: Session handshake before turn-based encounters.
- `0x06 PVP_ACTION`: Turn index, actor slot, action kind (`ATTACK` / `SKILL` / `GUARD` / `ITEM`), `skill_id`, `power`, and deterministic `rng_seed`.
- `0x07..0x08 PVP_STATE / PVE_BOSS_SYNC`: Synchronizes cooperative co-op boss HP/wave and player HP across peers.
- `0x09 ACK`: Sequence acknowledgment.

# keypeek-pers-battery

Sends the battery level of both keyboard halves to the PC over Raw HID, for the
KeyPeek-Pers overlay. It builds only into the central half (the right one), next to
`zmk-raw-hid` and `zmk-keypeek-layer-notifier`.

## Packet format

All packets are one Raw HID report (32 bytes, unused bytes are 0). Byte 0 is the
marker `0xBA`. KeyPeek's own markers are `0xF1` (key event), `0xF2` (Studio RPC)
and `0xFF` (layer state), so `0xBA` does not collide.

### Keyboard to PC: battery levels

| Byte | Value | Meaning |
| --- | --- | --- |
| 0 | `0xBA` | marker |
| 1 | `0x01` | packet type: levels |
| 2 | 0..100 or `0xFF` | central (right half) level in percent |
| 3 | N | number of peripherals (1 on this keyboard) |
| 4.. | 0..100 or `0xFF` | level of peripheral 0 (left half), then 1, ... |

`0xFF` means "not known yet". A peripheral level of `0` means the half is not
connected (ZMK reports 0 on disconnect).

Sent whenever a level changes and as the answer to a request.

### PC to keyboard: request current levels

| Byte | Value | Meaning |
| --- | --- | --- |
| 0 | `0xBA` | marker |
| 1 | `0x00` | packet type: request |

The keyboard answers with one levels packet. The app sends this right after it
connects, because levels are otherwise only sent when they change.

## Configuration

- `CONFIG_KEYPEEK_PERS_BATTERY` (default `y` when Raw HID is enabled on the central).
- `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y` in `charybdis_right.conf`
  makes the right half collect the left half's level.

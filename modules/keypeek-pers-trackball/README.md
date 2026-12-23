# keypeek-pers-trackball

Adjusts the trackball speed on the keyboard, controlled from the KeyPeek-Pers app. It
builds only into the central half (the right one, which has the trackball).

```
sensor -> PMW3610 driver -> this module -> ZMK -> PC
```

- The sensor always runs at `CONFIG_PMW3610_CPI` (3200). The module scales its counts down
  to the chosen speed and carries fractions over, so slow movement is not lost.
- On the layers in `scroll-layers` the module turns movement into scrolling. The driver's
  own `scroll-layers` and `CONFIG_PMW3610_SCROLL_TICK` are not used.
- The speeds are stored on the keyboard 3 seconds after the last change.
- `&to_slow <layer>`: tap (< 200 ms) switches to the layer, holding slows the trackball
  (pointer and scrolling) until release.

## Packet format

One Raw HID report (32 bytes, unused bytes are 0), marker `0xBB`. Numbers of two bytes are
little-endian.

### Keyboard to PC: state

| Byte | Meaning |
| --- | --- |
| 0 | `0xBB` |
| 1 | `0x01` |
| 2-3 | pointer speed in CPI, 100 to the sensor CPI (default 400) |
| 4-5 | scroll speed in percent, 25 to 400 (default 100) |
| 6 | slow mode speed in percent, 10 to 100 (default 50) |
| 7 | 1 while slow mode is held |
| 8-9 | sensor CPI, the highest pointer speed |

Sent as the answer to a request or a set packet, and when slow mode starts (after 200 ms)
or ends.

### PC to keyboard

| Bytes | Meaning |
| --- | --- |
| `0xBB 0x00` | request the state |
| `0xBB 0x02`, then bytes 2-6 as above | set the speeds; out-of-range values are clamped |

## Test

`tests/test_math.c` checks the arithmetic on a PC with any C compiler.

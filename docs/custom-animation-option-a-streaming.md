# Custom animation, Option A: prototype over BLE streaming

This is the experiment-first path. **No firmware change is needed** — the
firmware already accepts raw 88-byte frames into the framebuffer over the
next-gen BLE profile. You write the animation algorithm on the host, push
frames, look at the badge, iterate. When it looks right, port the same
algorithm to C using
[`custom-animation-option-c.md`](custom-animation-option-c.md).

Read `BadgeBLE.md` first: the whole protocol is short.

## What the firmware does for you

- `streaming_setting()` (`src/main.c:419`) stops all animations, clears `fb`,
  and sets `streaming_enabled`.
- `stream_bitmap()` (`src/main.c:431`) does
  `memcpy(fb, params, min(88, len))` — a straight framebuffer write.
- The TMR0 ISR (`src/main.c:1063`) keeps scanning `fb` to the LEDs the whole
  time, so the frame appears as soon as it lands.

So the contract is: **send 88 bytes, the display shows those 88 bytes**.
`fb[col]` is a `uint16_t`, little-endian on the wire, bit `row` (0 = top,
`LED_ROWS = 11`) set means that LED is on. There is no greyscale — brightness
is global, from `badge_cfg.led_brightness & 3` (blanking duty cycle in the
ISR), so design in 1-bit.

## Step 1 — build and flash a streaming-capable build

```sh
export PREFIX=../MRS_Toolchain_Linux_x64_V1.92/RISC-V_Embedded_GCC/bin/riscv-none-embed-
DEBUG=1 make clean all
```

`DEBUG=1` gives you the UART1 log at 921600 baud, which you will want when a
frame does not show up:

```sh
picocom -b921600 /dev/ttyUSB0 --imap lfcrlf
```

Match your badge variant (see the table in the main README) — e.g. add
`HARDWARE_REV1=1`, `KEY_COUNT=2`, or `HARDWARE_REV3=1`. Then flash:

```sh
make isp
```

Alternatively use a prebuilt release single image, which behaves identically
here. `make clean` matters whenever you change any of the variant flags.

## Step 2 — get the badge into a connectable state

Two ways, and the difference matters for scripting:

1. **Menu → BT-PAIRING** (`MENU_IDX_BLE`, `src/main.c:601`). This advertises
   *and* prints a PIN if `ble_security` is on. With security on, every write to
   `0xF057` is rejected with `ATT_ERR_UNLIKELY` until you write the 4-digit
   PIN to the legacy `0xFEE1` characteristic, or press the bypass button on
   the badge (`bt_pairing_bypass()`). See `BadgeBLE.md#authentication-optional`.
2. **Always-on BLE**: `ble_setting` with the always-on flag, or an already
   saved config. Advertising happens regardless of menu mode, but writes are
   still gated by `legacy_is_authorized()`.

`ble_security` defaults to off (`src/config.c:39`), so a fresh badge is open.
If a write silently does nothing with `ATT_ERR_UNLIKELY`, this is why.

## Step 3 — find the badge and its address

The default name is `LED Badge Magic` and the advertising UUID is `0xFEE0`
(`ADV_UUID` in `src/ble/peripheral.c`). Scan:

```sh
bluetoothctl
> scan on
```

Note the MAC. `example/streaming.sh` has a real one hard-coded at the top of
the file — replace it with yours.

The next-gen service is `0xF055`, the host **writes** to `0xF057`
(`ng.c` `RxCharUUID`) and can subscribe to `0xF056` for the one-byte return
code. You do not need notifications for streaming; the writes are fire and
forget.

## Step 4 — the three frames of the protocol

Every write to `0xF057` is: `[command][parameters...]` (`ng_parse`,
`src/ngctrl.c:197`).

| Write | Meaning |
|---|---|
| `02 00` | `streaming_setting` enter — stops animations, clears screen, sets `streaming_enabled = 1` |
| `03 <88 bytes>` | `stream_bitmap` — one full frame, straight into `fb` |
| `02 01` | `streaming_setting` leave — resumes normal animation |

All 88 bytes are one `uint16_t[44]`, little-endian. Sanity frames to send by
hand, in the order that finds bugs fastest:

- all-`ff` (`ff ff` × 44) — lights the whole matrix
- `01 00` × 44 — only the top row lights
- `00 00` ×5, `08 00`, then `00 00` ×38 — one pixel at column 5, row 3

Helpers that build these for you:

```python
def frame(cols):                      # cols: list of 44 ints, bit r = row r
    return bytes([b for c in cols for b in (c & 0xff, c >> 8)])

def pixel(cols, x, y, on=1):
    if 0 <= x < 44 and 0 <= y < 11:
        cols[x] = (cols[x] | (1 << y)) if on else (cols[x] & ~(1 << y))
```

## Step 5 — drive it with `bluetoothctl` first

Do one manual run before writing any script, so you know which part is broken.

```sh
bluetoothctl
> connect 5C:53:10:B8:3D:8F          # your badge's MAC
> Connection successful
> gatt.select-attribute 0000f057-0000-1000-8000-00805f9b34fb
> gatt.write 02 00                   # enter streaming
> gatt.write 03 ff ff ff ...         # 88 header bytes of frame
> gatt.write 02 01                   # leave streaming
```

`gatt.write` takes the payload as space-separated hex, so the attribute must
be selected first, and the same attribute stays selected until you change it.
The badge should go dark on `02 00` and show your frame on the `03`.

If you prefer the existing script as a template, `example/streaming.sh` is an
`expect` wrapper around exactly these commands — start there and adapt it.
One gotcha visible in it: `bluetoothctl` remembers the last connected device,
so the `scan on` block can be skipped once you have connected a badge in a
previous run.

## Step 6 — write a frame loop from the host

You want a steady stream of frames. The firmware has no pacing requirement;
each `03` overwrites `fb` immediately. But every `gatt.write` has round-trip
and scheduling overhead, so on the order of 10–30 frames per second over one
connection is realistic — measure it, do not assume.

A minimal Ubuntu-friendly driver using `bluetoothctl` is painful for a loop
(each `gatt.write` is a shell round trip), so for anything sustained use
Python with `bleak` or bluez's D-Bus API. Keep the algorithm in one pure
function so it ports 1:1 to C later:

```python
def render(t_ms):                # t_ms since start; returns 44 ints
    cols = [0] * 44
    x = (t_ms // 25) % 44        # a dot travelling right, one column per 25 ms
    cols[x] |= 1
    return cols
```

```python
import asyncio, time
from bleak import BleakClient

CTRL = "0000f057-0000-1000-8000-00805f9b34fb"

async def main(mac):
    async with BleakClient(mac) as c:
        await c.write_gatt_char(CTRL, bytes([0x02, 0x00]), response=False)
        t0 = time.monotonic()
        try:
            while True:
                frame = render(int((time.monotonic() - t0) * 1000))
                await c.write_gatt_char(
                    CTRL, bytes([0x03]) + frame_bytes(frame), response=False)
                await asyncio.sleep(0.04)     # tune to taste
        finally:
            await c.write_gatt_char(CTRL, bytes([0x02, 0x01]), response=False)

asyncio.run(main("5C:53:10:B8:3D:8F"))
```

Rules for `render()` so the port to C is trivial:

- **Integer arithmetic only.** No floats, no trig. The chip has no FPU
  (`FPU =` is empty in the Makefile) and `-Os`; a `sin()` per pixel becomes a
  softfloat call. Use a fixed-point LUT or the integer tricks in
  `src/animation.c` (`mod()`, `SIGNED_SHIFT`, `b16dialate`).
- **Pure function of `t` (or of a step counter).** No accumulated state the
  C version cannot reproduce, or you will port a different animation.
- **Bounds-check every pixel write**, exactly as `render` above does with
  `pixel()` — the C version must too (`game.c:43` is the pattern).
- **Stay inside 44 × 11.** Anything else is written into nothing.

## Step 7 — look at it, and check the edge cases

- **Tearing**: the ISR reads `fb` while the BLE task writes it, so a frame can
  be partly displayed during the `memcpy`. At ~80 scan passes per second this
  is usually invisible, and existing code does not guard it. If your animation
  is sensitive (hard cuts between full frames), that is the artifact to look
  for.
- **Frame rate**: compare the loop's `sleep` with what the badge actually
  shows. If the effect needs more than BLE gives, that is the signal the
  animation belongs on the badge — move to Option C.
- **A write does nothing**: check for `ATT_ERR_UNLIKELY` in the client
  (security, Step 2), and `streaming_enabled` never set means `stream_bitmap`
  returns `-1` (`main.c:432`) and the screen stays black on `03`.
- **Everything is dark after `02 00` and stays dark**: that is expected until
  the first `03`. Send the all-`ff` frame to confirm the pipeline.
- **`02 00` leaves the badge in streaming mode until `02 01`** — or until the
  connection drops and the animation is restarted from the menu. Do not
  assume you can write a frame without first sending `02 00` on a new
  connection unless a previous run left it in streaming mode; it is fine to
  send `02 00` again.

## Step 8 — decide what to keep

At this point you have: a `render(t)` you like, a measured achievable frame
rate, and a clear picture of how fast the effect needs to run. Two outcomes:

- **Needs a host in the loop.** Stop here; the script is the deliverable, and
  `example/streaming.sh` is the model for a tidy version.
- **Should run on the badge.** Carry `render()` unchanged into
  [`custom-animation-option-c.md`](custom-animation-option-c.md). The C
  function body is the Python one with `uint16_t cols[44]` instead of a list,
  and `t` playing the role of the TMOS tick counter — no reshaping of the
  algorithm should be needed if you followed the rules in Step 6.

## Checklist

- [ ] `DEBUG=1` build flashed, UART logs available
- [ ] badge connectable (menu BT-PAIRING, or always-on BLE), no security block
- [ ] manual `02 00` / `03` / `02 01` run works
- [ ] all-`ff` frame fills the matrix, one-pixel frame lands where expected
- [ ] frame loop runs, frame rate measured, tearing checked
- [ ] `render()` is pure, integer-only, bounds-checked
- [ ] decision recorded: host-driven or move to Option C

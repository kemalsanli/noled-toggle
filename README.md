# noled-toggle

A Tesla overlay that turns off the Nintendo Switch screen while keeping all controller input active. Play with the screen off.

Built for use cases like [Moonlight](https://github.com/FLAVOR-Corp/Moonlight-Switch) streaming, where you control a remote PC through the Switch but don't need the local display.

Works on all Switch models (V1, V2, Lite, OLED). Saves battery and prevents OLED burn-in.

## How to use

### Activate

1. Open the overlay menu (default: **L + DPad Down + Right Stick**)
2. Select **noled-toggle** and **hold A for 2.5 seconds**
3. Progress bar fills up, then the screen turns off
4. All controller input continues to reach the running application

If you release A before the bar fills, nothing happens — you return to the overlay menu.

### Deactivate

Hold **L + R + B** to exit:

| Phase | Duration | What happens |
|-------|----------|--------------|
| Silent | 0–5 s | Screen stays off. Nothing visible. Prevents accidental exits. |
| Visual | 5–6.5 s | Screen turns on. "Keep pressing..." with a progress bar. |

If you release during either phase, the screen turns back off and you continue where you left off.

### Backup exits

| Method | How |
|--------|-----|
| Tesla combo | **L + DPad Down + Right Stick** — overlay system closes the overlay automatically |
| Power button | Device sleeps → wake up → overlay exits cleanly |

You can never get stuck. There are always multiple ways to restore the screen.

## How it works

- **Backlight control** — Calls `lblSwitchBacklightOff` / `lblSwitchBacklightOn` via the `lbl` system service to toggle the hardware backlight.
- **Input passthrough** — Tesla overlays read HID state independently from the running application. The game/app always receives all controller input regardless of the overlay.
- **Stay-awake** — Always active. Sends `ReportUserIsActive` (command 5) to `idle:sys` every 30 seconds, preventing auto-sleep without modifying any system settings.
- **Sleep/wake detection** — Monitors frame timing gaps. If the device sleeps and wakes, the overlay detects the pause and exits cleanly.

No system settings are changed. If the overlay crashes, the device returns to normal automatically.

## Installation

1. You need [Ultrahand Overlay](https://github.com/ppkantorski/Ultrahand-Overlay) or [Tesla Menu](https://github.com/WerWolv/Tesla-Menu) with `nx-ovlloader`.
2. Download `noled-toggle.ovl` from [Releases](https://github.com/kemalsanli/noled-toggle/releases).
3. Copy it to `/switch/.overlays/` on your SD card.

## Building from source

Requires [devkitPro](https://devkitpro.org/) with the `switch-dev` group installed.

```bash
git clone --recursive https://github.com/kemalsanli/noled-toggle.git
cd noled-toggle
make
```

Output: `noled-toggle.ovl`

## Compatibility

- All Nintendo Switch models (V1, V2, Lite, OLED)
- [Ultrahand Overlay](https://github.com/ppkantorski/Ultrahand-Overlay), [Tesla Menu](https://github.com/WerWolv/Tesla-Menu), or any `.ovl`-compatible overlay loader
- Built with [libtesla](https://github.com/WerWolv/libtesla)
- Atmosphere CFW

## See also

- [noled](https://github.com/kemalsanli/noled) — Simple screen-off overlay (any button to exit, no input passthrough)

## License

[GPL-2.0](LICENSE)

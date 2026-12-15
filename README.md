# CYD Music Player

A touch-screen music player for the **CYD (ESP32-2432S028)** board, connected over USB to a **Fedora Linux** PC. The board shows the track that is currently playing (title, artist and album art), has touch buttons for previous / play-pause / next, and supports a custom wallpaper.

The PC reads playback info through `playerctl` (MPRIS) and sends it to the board over serial. The board's buttons travel the opposite way and control the PC's player.

## Features

- Real-time title, artist and playback state (playing/paused)
- Album art (falls back to a vinyl record when the player provides none)
- Touch buttons: previous track, play/pause, next track
- Custom wallpaper, stored in the board's flash memory
- White and black interface, in inverted portrait mode (180°)
- Ignores the web browser (Brave by default) so it only controls your music player
- Runs in the background as a systemd service

## Hardware

- **ESP32-2432S028** CYD board (2.8" ILI9341 display, 240x320, XPT2046 touch)
- USB cable (the board uses a CH340 USB-serial chip, which shows up as `/dev/ttyUSB0`)
- A PC running Fedora

Pins used (already configured in the project):

| Component | Pins |
|---|---|
| Display (HSPI) | MISO 12, MOSI 13, SCLK 14, CS 15, DC 2, backlight 21 |
| Touch (VSPI) | CLK 25, MISO 39, MOSI 32, CS 33, IRQ 36 |

## How it works

```
[Fedora]                                          [CYD]
 player.py ── title|artist|status ────────────►  draws text
           ── album art (RGB565 110x110) ─────►  draws cover
           ◄── previous / play-pause / next ───  touch buttons
 fundo.py  ── wallpaper (240x320) ────────────►  saves to flash
```

Serial runs at **921600 baud**.

Protocol (text lines ending in `\n`):

| Direction | Message | Meaning |
|---|---|---|
| PC → CYD | `title\|artist\|status` | Current track (`status` = `Playing`, `Paused` or `Stopped`) |
| PC → CYD | `ART` + 24,200 bytes | 110x110 album art in RGB565 (little-endian) |
| PC → CYD | `NOART` | No album art: shows the vinyl record |
| PC → CYD | `FUNDO` + 153,600 bytes | 240x320 wallpaper in RGB565, sent in 1 KB blocks; the board acknowledges each block with `K` |
| CYD → PC | `previous`, `play-pause`, `next` | Command from the button that was touched |

## Project structure

```
cyd-player/
├── platformio.ini   # firmware configuration
├── src/
│   └── main.cpp     # CYD firmware (interface, touch, wallpaper)
├── player.py        # PC script: reads the player and talks to the board
└── fundo.py         # sends the wallpaper to the board
```

## Installation

### 1. Dependencies on Fedora

```bash
sudo dnf install pipx git playerctl python3-pyserial python3-pillow
pipx install platformio
sudo usermod -aG dialout $USER
```

After `usermod`, **log out and back in** (or reboot) so the `dialout` group takes effect.

Plug in the board and check that it showed up:

```bash
ls /dev/ttyUSB*
```

If `/dev/ttyUSB0` does not appear even with the board connected, see [Troubleshooting](#troubleshooting).

### 2. Flash the firmware

```bash
git clone <REPOSITORY-URL>
cd cyd-player
pio run -t upload
```

The first build takes a while because it downloads the ESP32 toolchain and libraries. If the upload hangs at `Connecting...`, hold the board's **BOOT** button until it starts.

### 3. Run

Start playing music in any MPRIS-compatible player (Spotify, VLC, etc.) and run:

```bash
python3 player.py
```

The track should appear on the board, and the buttons should control the player.

### 4. Wallpaper (optional)

```bash
python3 fundo.py /path/to/image.jpg
```

- The image is center-cropped to the 240x320 aspect ratio and darkened so the text stays readable.
- The transfer takes 5 to 10 seconds (a bit longer the first time, since the board formats its flash).
- The image is saved in the board's flash: **you don't need to send it again** after a reboot or after re-flashing the firmware.
- The script stops and restarts the `cyd-player` service by itself, if it exists, to free up the serial port.
- To change the brightness, edit `BRILHO` at the top of `fundo.py` (1 = original, lower = darker) and run it again.

### 5. Start on boot (systemd)

Create `~/.config/systemd/user/cyd-player.service`:

```ini
[Unit]
Description=Music player on the CYD
StartLimitIntervalSec=0

[Service]
ExecStart=/usr/bin/python3 -u %h/projects/cyd-player/player.py
WorkingDirectory=%h/projects/cyd-player
Restart=always
RestartSec=5

[Install]
WantedBy=default.target
```

Adjust the path if the project lives somewhere else. Then:

```bash
systemctl --user daemon-reload
systemctl --user enable --now cyd-player.service
```

Useful commands:

```bash
systemctl --user status cyd-player        # check that it is running
journalctl --user -u cyd-player -f        # live log
systemctl --user restart cyd-player       # restart after editing player.py
```

To flash new firmware, stop the service first (it holds the serial port):

```bash
systemctl --user stop cyd-player
pio run -t upload
systemctl --user start cyd-player
```

## Configuration

| What | Where | Default |
|---|---|---|
| Serial port | `PORTA` in `player.py` and `fundo.py` | `/dev/ttyUSB0` |
| Ignored players | `IGNORAR` in `player.py` (comma-separated for several) | `brave` |
| Wallpaper brightness | `BRILHO` in `fundo.py` | `0.45` |
| Screen rotation | `tft.setRotation` and `ts.setRotation` in `main.cpp` | `2` (inverted portrait) |
| Touch calibration | `X_MIN`, `X_MAX`, `Y_MIN`, `Y_MAX` in `main.cpp` | `200, 3700, 240, 3800` |
| Interface colors | constants at the top of `main.cpp` | white and gray |

Rotations: `0` portrait, `2` inverted portrait (180°), `1` and `3` landscape. If you change the rotation, note that the layout was designed for 240x320.

## Troubleshooting

**`/dev/ttyUSB0` does not appear.** The `brltty` service (braille screen reader) sometimes grabs the CH340 chip. Run `sudo dnf remove brltty` (or `sudo systemctl mask brltty`) and replug the board. Use `sudo dmesg | tail` to see what the system detected.

**Error `VSPI_HOST was not declared`.** TFT_eSPI does not support Arduino-ESP32 core 3.x yet. That is why `platformio.ini` pins `espressif32@6.9.0`. Do not update the platform.

**Error `no matching function for call to XPT2046_Touchscreen::begin(SPIClass&)`.** The version in the PlatformIO registry is outdated. Use the GitHub version in `lib_deps`: `https://github.com/PaulStoffregen/XPT2046_Touchscreen.git`.

**White background or swapped colors.** Some boards ship with an inverted panel. The project already uses `-DTFT_INVERSION_ON=1`. Boards with **two USB ports** usually use a different controller (ST7789) and need a different driver in `platformio.ini`.

**The board stays on "Aguardando...".** Usually a serial speed mismatch (old firmware at 115200 baud) or the port being held by another process. Stop the service, re-flash the firmware and start it again. To test without the service, run `python3 player.py` directly in a terminal.

**Touch lands in the wrong place.** Adjust `X_MIN`, `X_MAX`, `Y_MIN`, `Y_MAX` in `main.cpp`. With a different rotation, the mapping may need adjusting too.

**The browser shows up instead of the music.** Run `playerctl -l` to list the active players and add the browser's name to `IGNORAR`.

**Album art does not show (only the record).** Run `playerctl metadata mpris:artUrl` while a track is playing. If it comes back empty, the player does not provide album art.

**Upload fails because the port is busy.** Stop the service (`systemctl --user stop cyd-player`) and close any open `python3 player.py` or serial monitor.

## Notes

- The display font only supports ASCII characters, so `player.py` strips accents from titles and artists.
- It only works with players that expose MPRIS (Spotify, VLC, mpv with a plugin, browsers, etc.).

## Libraries used

- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI)
- [XPT2046_Touchscreen](https://github.com/PaulStoffregen/XPT2046_Touchscreen)
- [pySerial](https://github.com/pyserial/pyserial) and [Pillow](https://python-pillow.org/)
- [playerctl](https://github.com/altdesktop/playerctl)

## GitHub tip

Create a `.gitignore` in the repository root so generated files are not committed:

```
.pio/
.vscode/
__pycache__/
```

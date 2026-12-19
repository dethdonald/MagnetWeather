# Weather Magnet

Battery-powered e-ink fridge magnet showing outdoor weather, indoor temperature and a
5-day forecast. Runs on the **Elecrow CrowPanel ESP32-S3 2.13" E-Paper** (DIE01021S).

![screen](docs/screen.png)

<img src="docs/setup-page.png" width="300" alt="setup page">

- Outdoor temperature, conditions, today's high/low and chance of rain/snow (big, left)
- Indoor temperature and humidity from an AHT20 (big, left bottom)
- 5-day forecast (right column)
- **Charge warning** a set number of days (default 7) before the battery is expected
  to run out, e.g. "Charge me in ~5 days"
- Hand-drawn weather icons and handwritten fonts (Gaegu + Comic Neue)
- Weather from [Open-Meteo](https://open-meteo.com) (free, no API key)
- Deep sleep between updates; optional quiet hours (e.g. no updates overnight)
- Setup web page (Wi-Fi, location, units, refresh interval, updates)
- Over-the-air updates from this repo's GitHub Releases

## Hardware

| Part | Notes |
|---|---|
| CrowPanel ESP32-S3 2.13" E-Paper | the board |
| 503450 LiPo (1000 mAh) | to the board's BAT socket (SH1.0 2-pin, check polarity) |
| AHT20 module | indoor temp/humidity |
| MAX17048 LiPo fuel gauge module | *optional*: measures the battery for accurate warnings (the board doesn't connect the battery to any ESP32 pin) |

Both modules share the board's **GPIO_D** 4-pin connector (I2C):

| GPIO_D pin | AHT20 | MAX17048 |
|---|---|---|
| GND | GND | GND |
| 3V3 | VIN | VIN/VCC |
| IO41 | SDA | SDA |
| IO40 | SCL | SCL |

The MAX17048 also needs its **BAT+ / BAT-** pads connected across the battery (in
parallel with the lead going to the board). If SDA and SCL are swapped, the firmware
notices and swaps them automatically.

## First flash

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or `pip install platformio`).
2. Plug the board in over USB-C and run:
   ```
   pio run -t upload
   pio device monitor      # optional: watch the log
   ```
3. On first boot the screen shows **SETUP MODE**.

## Setup mode

- First boot (no Wi-Fi/location saved), or **press the side wheel in and hold it for
  10 seconds** (it's the only button you can reach in the case; MENU/EXIT face the
  battery). After about a second the screen says "Keep holding…", then switches to setup mode.
- Join the Wi-Fi hotspot shown on screen (`WeatherMagnet-XXXX`); the setup page opens
  automatically, or browse to `http://192.168.4.1`. If the magnet is already on your home
  Wi-Fi you can also use the IP shown on screen or `http://weathermagnet.local`.
- Pick your network → **Connect now** → search your city → adjust settings → **Save & finish**.
- The magnet stays awake (LED on) until you press **Save & finish**, then goes back to
  normal mode. **Exit without saving** also returns to normal mode.
- A short press of the wheel while it's asleep just refreshes the screen right away.

## Turning the screen

**Roll the side wheel** to turn the screen 90° (up = clockwise, down = back). It cycles
through landscape, portrait and both flipped versions, so it reads right however the
magnet is hung. Portrait has its own layout (outdoor on top, indoor in the middle, the
5 days as columns along the bottom). Turning redraws right away from the saved weather
without using Wi-Fi, and the orientation is remembered. It can also be set under
**Screen** on the setup page.

<img src="docs/screen-portrait.png" width="150" alt="portrait layout">

## Messages

Put a short message in the top bar from anywhere, with an expiry time.

1. Download **MagnetMessage.exe** from the latest release (or run
   `python tools/magnet-message/magnet_message.py`).
2. First run: paste a GitHub token with only the **gist** scope (github.com > Settings >
   Developer settings > Personal access tokens > Tokens (classic)). The app makes a secret
   gist and shows its ID.
3. Enter that ID on the magnet's setup page under **Messages** and press Save.
4. Type a message, pick how long it stays, press **Send to magnet**.

The magnet picks it up at its next weather refresh and takes it down when it expires
(it wakes for that if needed). About 30 characters fit; longer ones are cut short. The
charge warning, when it shows, takes the bar instead.

## Holidays

On a holiday the top bar shows a line like "Happy Thanksgiving!" all day. The standard US
holidays are built in (plus Maine's Patriots' Day). On the setup page, open
**Holidays & your own dates** to switch each one on or off, change its text, and add
your own yearly dates (birthdays, anniversaries). A remote message comes first.
On a built-in holiday its hand-drawn symbol (assets/holidays/<id>_30x30.png, then
`python3 tools/png2icons.py`) replaces the house. **Try it on the screen** on that page
previews any date.

## Charge warning

The screen shows **Charge me in ~N days** when the battery is expected to run out
within the number of days set on the setup page (default 7), and **Charge me now!**
inside the last day.

- **With a MAX17048:** the estimate comes from the measured % and how fast it has been
  dropping. Charging is detected automatically.
- **Without one:** the magnet counts the charge it uses (time awake on Wi-Fi plus time
  asleep) against the battery capacity you enter. After two days it switches to your
  real average use. The count restarts when:
  - the board powers up from a flat or disconnected battery,
  - you press **I just charged the battery** on the setup page, or
  - you press the wheel once while the warning is showing.
- For better estimates without a gauge, measure the current while asleep with a
  multimeter and enter it under Battery → Advanced (default 150 µA).

## Releasing updates

The workflow in `.github/workflows/build.yml` builds on every push. To publish an update:

```
git tag v1.0.1
git push origin v1.0.1
```

GitHub Actions builds `firmware.bin` with that version number baked in and attaches it
to a Release. Magnets with **automatic updates** turned on check once a day (only when
the battery is above 25% or charging) and install newer releases. You can also press
**Check for update** in the setup page, or upload a `.bin` file there by hand.

Builds from GitHub already know which repo they came from. For a magnet you flashed
from your computer, enter `owner/repo` under **Updates** in the setup page. A private
repo also needs a fine-grained token with read access to Contents.

## Notes

- Use version tags like `v1.2.3`. A release only installs if its number is higher.
- HTTPS certificates aren't verified (GitHub API, firmware download). That keeps the
  updater working when GitHub rotates certificates. To tighten it, embed root CAs and
  replace `setInsecure()` in `src/updater.cpp`.
- Weather requests use plain HTTP to Open-Meteo (faster and less battery; no secrets sent).
- Battery life: roughly 3–5 months on 1000 mAh at a 30-minute interval with quiet
  hours, depending on how much the board draws while asleep.
- The setup hotspot is open (no password) and only runs while you're in setup mode.

## Icons and fonts

- **Icons** are hand-drawn PNGs in `assets/icons/`: `<name>_44.png` (current conditions)
  and `<name>_20.png` (5-day column), 1-bit black on white. Other hand-drawn graphics
  (currently the indoor house, `house_30x30.png`) live in `assets/graphics/` named
  `<name>_<W>x<H>.png`. After editing any of them, run `python3 tools/png2icons.py` to
  regenerate `src/icon_bitmaps.h`, then commit both.
- **Divider lines** are drawn with a hand-drawn wobble that changes on every refresh.
- **Fonts** are made from the TTFs in `fonts/` by `sh tools/make_fonts.sh` (needs
  `pip install pillow`): Gaegu for the left side and message screens, Comic Neue for the
  5-day column. Both are under the SIL Open Font License (`fonts/OFL-*.txt`).

## Code layout

| File | What it does |
|---|---|
| `src/main.cpp` | wake → sensors → weather → daily update check → draw → sleep; wheel hold |
| `src/portal.cpp`, `src/web_page.h` | setup-mode hotspot, captive portal, web page and API |
| `src/display.cpp`, `src/icons.cpp` | screen layouts; draws the icon bitmaps |
| `src/battlife.cpp` | days-of-battery-left estimate for the charge warning |
| `src/fonts/`, `src/icon_bitmaps.h` | generated from `fonts/` and `assets/icons/` (see above) |
| `src/epd.cpp` | SSD1680 e-paper driver (init sequence from Elecrow's firmware) |
| `src/weather.cpp` | Open-Meteo forecast and city search |
| `src/sensors.cpp` | AHT20 + MAX17048 |
| `src/updater.cpp` | GitHub Releases check + OTA install |
| `src/settings.cpp` | settings saved in flash (Preferences) |

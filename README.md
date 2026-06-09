# 🚲 Cyclist Weather Station

An IoT weather station for cyclists. An **ESP32** drives two **8×8 WS2812B RGB
LED panels** that backlight **3D-printed icons** (sun, cloud, rain drops, and a
riding icon). Each panel region lights a solid color: the weather icons turn on
based on conditions, and the **riding icon** glows **green / yellow / red** to
tell you whether it's a good day to ride.
A modern **React web app** pulls live data from
[OpenWeatherMap](https://openweathermap.org/), computes the cycling score, and
pushes commands to the device over your local WiFi.

```
┌─────────────┐   weather    ┌──────────────┐   POST /state   ┌──────────────┐
│ OpenWeather │ ───────────► │  React app   │ ──────────────► │    ESP32     │
│     Map     │              │ (browser)    │                 │  + 2× 8×8    │
└─────────────┘              │ scores ride  │ ◄────────────── │  WS2812B     │
                             └──────────────┘   GET /status   └──────────────┘
```

## Architecture

The **web app** does the work: it fetches the weather, computes the
cycling-friendliness score, and sends a small JSON command to the ESP32. The
firmware just renders whatever state it's told to. This keeps the device simple
and your API key off the hardware.

**Device command** (`POST /state`):
```json
{ "sun": true, "cloud": true, "rain": 1, "bike": "green", "brightness": 120 }
```
- `rain`: `0` none · `1` light (one drop) · `2` heavy (two drops)
- `bike`: `"green"` perfect · `"yellow"` caution · `"red"` don't ride

---

## 1. Hardware

| Part | Notes |
|------|-------|
| ESP32 dev board | Any (e.g. ESP32-WROOM DevKit) |
| 2× WS2812B 8×8 panel | 128 LEDs total |
| 5V power supply | **≥ 2–3 A** — do *not* power 128 LEDs from USB |
| 330 Ω resistor | in series on the data line |
| 1000 µF capacitor | across 5V / GND near the first panel |

**Wiring (single data chain):**
```
ESP32 GPIO5 ──[330Ω]── DIN(Panel0)
                       DOUT(Panel0) ── DIN(Panel1)
5V PSU (+) ──────────── 5V of both panels
5V PSU (−) ──────────── GND of both panels  AND  ESP32 GND  (common ground!)
```
- If a zone looks mirrored/scrambled, set `SERPENTINE false` in the firmware.

**Icon zone map** — all four icons share one 8×8 matrix. Each cell is tagged
`1`=sun · `2`=cloud · `3`=rain · `4`=riding · `0`=off:

```
. 1 1 1 1 . . .     1 sun    → yellow
. 1 1 1 1 . . .     2 cloud  → white
. 1 1 1 1 . . .     3 rain   → blue
. . . 2 2 2 2 .     4 riding → green / yellow / red
. . . 2 2 2 2 .
. . . 2 2 2 2 .
. 4 4 . 3 3 3 .
. 4 4 . 3 3 3 .
```
Edit `ZONE_MAP` in the firmware (and the matching one in
`webapp/src/lib/ledModel.js`) to reshape the icons. By default the same map is
mirrored onto both panels (`MIRROR_PANELS`); set `PANELS 1` if you wired only one.

---

## 2. Firmware (ESP32)

1. Install the **Arduino IDE** + the **ESP32 board package** (Espressif).
2. Install libraries via Library Manager: **FastLED** and **ArduinoJson** (v6).
3. Open `firmware/cyclist_weather_station/cyclist_weather_station.ino`.
4. Set `WIFI_SSID` / `WIFI_PASSWORD` (and `LED_PIN` if not GPIO5).
5. Select board **ESP32 Dev Module**, upload.
6. Open Serial Monitor @ 115200 baud — it prints the IP and confirms
   `mDNS: http://cyclist.local`. The web app reaches it by that name, so you
   normally don't need the IP.

---

## 3. Web app

```bash
cd webapp
npm install
npm run dev
```
Open the printed URL (e.g. `http://localhost:5173`).

The API key and device address are **baked into** `webapp/src/config.js` — no
login needed. In **Settings** you only:
- Tap **📍 Use current location**, *or* type a **city / ZIP code** and **pick
  from the dropdown** of matches.
- Adjust **brightness**, then **Save & refresh**.

(Browser geolocation needs a secure context — it works on `http://localhost`
but not over a plain `http://` LAN IP. The dropdown picker always works.)

The app finds the ESP32 automatically at **`cyclist.local`** (mDNS), so there's
no IP to enter. If your network can't resolve `.local` names, set `DEVICE_HOST`
in `config.js` to the device's IP instead.

The app refreshes every 10 minutes and re-syncs the panels. The on-screen **LED
preview** mirrors exactly what the hardware shows, and Settings shows whether the
device is online.

> **Edit `webapp/src/config.js`** to change the baked-in API key, device host,
> or default location.

### ⚠️ Important: HTTP only
Browsers block "mixed content", so an **HTTPS** page cannot talk to your ESP32's
plain `http://`. Run the app locally (`npm run dev`, served over
`http://localhost`) or host it over **HTTP** on your LAN. Both the browser and
the ESP32 must be on the **same WiFi network**.

---

## 4. Cycling score

`webapp/src/lib/cyclingScore.js` starts at 100 and subtracts for rain/snow,
incoming rain, wind, uncomfortable temperature (uses *feels-like*), and poor
visibility. Verdict: **≥70 green**, **40–69 yellow**, **<40 red**. Tune the
thresholds to your own tolerance.

## 5. Customizing the zones
The icon map lives in two places that must stay in sync:
- Firmware: `ZONE_MAP` (codes via `Z_SUN`, `Z_CLOUD`, `Z_RAIN`, `Z_RIDE`)
- Web preview: `ZONE_MAP` in `webapp/src/lib/ledModel.js`

Each cell is a zone code (row 0 = top, col 0 = left). Colors live in
`zoneColor()` (firmware) and `COLORS` (web).

## Project layout
```
cyclist-weather-station/
├── firmware/cyclist_weather_station/   # ESP32 Arduino sketch
└── webapp/                             # React (Vite) companion app
    └── src/
        ├── lib/        # weather, scoring, LED model, device client
        └── components/ # WeatherCard, Verdict, LedPanels, Settings
```

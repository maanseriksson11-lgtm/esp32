# ESP32-S3 Weather Clock

Big clock + local weather for the **Waveshare ESP32-S3-Touch-LCD-7B** (1024×600).

![preview](preview.png)

- Time: NTP, timezone taken automatically from your location (re-checked every 10 min, so DST follows).
- Location: guessed from your public IP (`ipwho.is`), or fixed in `secrets.h`.
- Weather: [Open-Meteo](https://open-meteo.com) (no API key) — icon, temperature, condition, feels-like, humidity, wind.
- Weather animation inside the weather tile: rain, snow, thunderstorms with lightning, drifting clouds, fog, twinkling stars at night. (Add `#define DISABLE_ANIMATION` in `secrets.h` to turn it off.)
- Background colour changes with the weather and day/night.
- No UI library: a small anti-aliased renderer (`src/gfx.*`, TrueType text via stb_truetype with the Poppins font, SIL OFL) draws straight into a PSRAM framebuffer.

## Easy install (no tools needed)

Open the install page, plug in the board (USB-C port marked **UART**) and click **Install**
(Chrome or Edge): `https://maanseriksson11-lgtm.github.io/esp32/`
The page is rebuilt automatically from `main`. A plain `firmware.bin` is also on the
[latest release](../../releases/latest).

## Build & flash (developers)

`pio run -t upload && pio device monitor` (PlatformIO, Arduino core 3.x via pioarduino).
Use the USB-C port marked UART. Optional settings (fixed location, Fahrenheit) go in
`include/secrets.h` — copy `include/secrets.example.h`.

## WiFi setup (on the screen)

On first boot the display shows a list of nearby networks. Tap yours, type the password on the
on-screen keyboard and press **Connect**. Use **Other network** for a hidden network. The login is
saved on the device. To change network later, **press and hold anywhere on the clock for 2 seconds**.
If the saved network can't be reached at boot, the setup screen opens by itself.

## Preview the UI without hardware

```
mkdir -p host/out
g++ -O2 -std=c++17 -Isrc host/preview.cpp src/gfx.cpp src/render.cpp src/font_bold.cpp src/font_medium.cpp -o host/out/preview
./host/out/preview host/out   # writes .ppm screenshots for several weather types
```

Also: `g++ -O2 -std=c++17 -Isrc host/ui_preview.cpp src/setup_ui.cpp src/gfx.cpp src/font_bold.cpp src/font_medium.cpp -o host/out/ui_preview && host/out/ui_preview host/out` runs the keyboard/setup logic tests and renders its screens.

## Tuning

`src/main.cpp` has the panel pin map and timings (`PCLK_HZ`, `HSYNC_*`, `VSYNC_*`). If the image is
shifted, shimmering or blank, adjust these first. Backlight is on/off through the CH422G expander.

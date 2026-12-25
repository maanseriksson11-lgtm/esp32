# ESP32-S3 Weather Clock

Big clock + local weather for the **Waveshare ESP32-S3-Touch-LCD-7B** (1024×600).

![preview](preview.png)

- Time: NTP, timezone taken automatically from your location (re-checked every 10 min, so DST follows).
- Location: guessed from your public IP (`ipwho.is`), or fixed in `secrets.h`.
- Weather: [Open-Meteo](https://open-meteo.com) (no API key) — icon, temperature, condition, feels-like, humidity, wind.
- Background colour changes with the weather and day/night.
- No UI library: a small anti-aliased renderer (`src/gfx.*`, TrueType text via stb_truetype with the Poppins font, SIL OFL) draws straight into a PSRAM framebuffer.

## Build & flash

1. `cp include/secrets.example.h include/secrets.h` and set your WiFi name/password
   (optionally a fixed location, or `USE_IMPERIAL`).
2. `pio run -t upload && pio device monitor` (PlatformIO, Arduino core 3.x via pioarduino).
   Use the USB-C port marked UART.

## Preview the UI without hardware

```
mkdir -p host/out
g++ -O2 -std=c++17 -Isrc host/preview.cpp src/gfx.cpp src/render.cpp src/font_bold.cpp src/font_medium.cpp -o host/out/preview
./host/out/preview host/out   # writes .ppm screenshots for several weather types
```

## Tuning

`src/main.cpp` has the panel pin map and timings (`PCLK_HZ`, `HSYNC_*`, `VSYNC_*`). If the image is
shifted, shimmering or blank, adjust these first. Backlight is on/off through the CH422G expander.

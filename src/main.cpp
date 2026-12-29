// Weather clock for the Waveshare ESP32-S3-Touch-LCD-7B (1024x600 RGB panel).
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"

#include <Preferences.h>
#if __has_include("secrets.h")
#include "secrets.h"  // optional: default WiFi, fixed location, units
#endif

#include "gfx.h"
#include "render.h"
#include "anim.h"
#include "setup_ui.h"
#include "touch.h"
#include "weather.h"

static const bool IMPERIAL = false;  // always Celsius and km/h (the clock is always 24-hour)

// ---- board definition (Waveshare ESP32-S3-Touch-LCD-7B) -----------------------------------------
static constexpr int H_RES = 1024, V_RES = 600;
// Panel timings. If the picture is shifted, shimmers or is blank, tune these first.
static constexpr uint32_t PCLK_HZ = 30 * 1000 * 1000;
static constexpr int HSYNC_PW = 20, HSYNC_BP = 140, HSYNC_FP = 160;
static constexpr int VSYNC_PW = 3, VSYNC_BP = 20, VSYNC_FP = 12;

static constexpr int PIN_DE = 5, PIN_VSYNC = 3, PIN_HSYNC = 46, PIN_PCLK = 7;
static constexpr int PIN_I2C_SDA = 8, PIN_I2C_SCL = 9, PIN_TOUCH_INT = 4;
// RGB565 data lines, LSB first: B3..B7, G2..G7, R3..R7
static constexpr int PIN_DATA[16] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};

// CH422G I/O expander drives reset + backlight.
static constexpr uint8_t CH422G_MODE = 0x24, CH422G_OUT = 0x38;
static constexpr uint8_t EXIO_TP_RST = 1 << 0, EXIO_BACKLIGHT = 1 << 1, EXIO_LCD_RST = 1 << 2, EXIO_SD_CS = 1 << 3;

static esp_lcd_panel_handle_t panel;
static uint16_t* frame;       // back buffer in PSRAM (what gets sent to the panel)
static uint16_t* staticFrame; // the rendered clock screen, redrawn once per second
static Canvas staticCanvas;
static Canvas canvas;

static bool ch422gWrite(uint8_t addr, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

static void initDisplay() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  Wire.setTimeOut(50);
  // The I/O expander drives the backlight and the resets. If it does not answer (noisy power right after
  // plugging in), try again instead of carrying on with a dead display.
  for (int attempt = 0; attempt < 10 && !ch422gWrite(CH422G_MODE, 0x01); attempt++) {
    Serial.println("CH422G did not answer, retrying");
    delay(100);
  }
  Serial.printf("PSRAM: %u bytes, free internal RAM: %u bytes\n", (unsigned)ESP.getPsramSize(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  pinMode(PIN_TOUCH_INT, OUTPUT);
  digitalWrite(PIN_TOUCH_INT, LOW);  // INT low while TP_RST rises selects touch I2C address 0x14
  ch422gWrite(CH422G_OUT, EXIO_SD_CS);  // everything in reset, backlight off
  delay(20);
  ch422gWrite(CH422G_OUT, EXIO_SD_CS | EXIO_LCD_RST | EXIO_TP_RST);
  delay(10);
  pinMode(PIN_TOUCH_INT, INPUT);
  delay(50);
  touchBegin();

  esp_lcd_rgb_panel_config_t cfg = {};
  cfg.clk_src = LCD_CLK_SRC_DEFAULT;
  cfg.timings.pclk_hz = PCLK_HZ;
  cfg.timings.h_res = H_RES;
  cfg.timings.v_res = V_RES;
  cfg.timings.hsync_pulse_width = HSYNC_PW;
  cfg.timings.hsync_back_porch = HSYNC_BP;
  cfg.timings.hsync_front_porch = HSYNC_FP;
  cfg.timings.vsync_pulse_width = VSYNC_PW;
  cfg.timings.vsync_back_porch = VSYNC_BP;
  cfg.timings.vsync_front_porch = VSYNC_FP;
  cfg.timings.flags.pclk_active_neg = 1;
  cfg.data_width = 16;
  cfg.num_fbs = 1;
  cfg.bounce_buffer_size_px = H_RES * 10;  // keeps the panel fed while WiFi/PSRAM are busy
  cfg.hsync_gpio_num = (gpio_num_t)PIN_HSYNC;
  cfg.vsync_gpio_num = (gpio_num_t)PIN_VSYNC;
  cfg.de_gpio_num = (gpio_num_t)PIN_DE;
  cfg.pclk_gpio_num = (gpio_num_t)PIN_PCLK;
  cfg.disp_gpio_num = GPIO_NUM_NC;
  for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = (gpio_num_t)PIN_DATA[i];
  cfg.flags.fb_in_psram = 1;
  ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&cfg, &panel));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel));

  frame = (uint16_t*)heap_caps_malloc((size_t)H_RES * V_RES * 2, MALLOC_CAP_SPIRAM);
  staticFrame = (uint16_t*)heap_caps_malloc((size_t)H_RES * V_RES * 2, MALLOC_CAP_SPIRAM);
  if (!frame || !staticFrame) {
    Serial.println("Out of PSRAM: cannot allocate the screen buffers");
    for (;;) delay(1000);
  }
  canvas = Canvas{frame, H_RES, V_RES};
  staticCanvas = Canvas{staticFrame, H_RES, V_RES};
}

static void backlight(bool on) {
  ch422gWrite(CH422G_OUT, EXIO_SD_CS | EXIO_LCD_RST | EXIO_TP_RST | (on ? EXIO_BACKLIGHT : 0));
}

// The backlight is never switched off, so just say "on" again every few seconds. This repairs a one-off
// lost I2C message or a glitch of the I/O expander without any visible effect.
static void keepBacklightOn() {
  static uint32_t last = 0;
  if (millis() - last > 3000) { last = millis(); backlight(true); }
}

static void present() { esp_lcd_panel_draw_bitmap(panel, 0, 0, H_RES, V_RES, frame); }

// ---- weather in a background task ----------------------------------------------------------------
static Weather shared;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile int syncedOffset = INT32_MIN;

static void weatherTask(void*) {
  Weather local;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) { vTaskDelay(pdMS_TO_TICKS(2000)); continue; }
    bool ok = weatherUpdate(local, IMPERIAL);
    if (ok) {
      portENTER_CRITICAL(&mux);
      shared = local;
      portEXIT_CRITICAL(&mux);
      if (local.utcOffset != syncedOffset) {
        configTime(local.utcOffset, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        syncedOffset = local.utcOffset;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(ok ? 10 * 60 * 1000 : 30 * 1000));
  }
}

// ---- WiFi credentials + on-screen setup ---------------------------------------------------------
static Preferences prefs;
static SetupUI ui;
enum Mode { CLOCK, SETUP };
static Mode mode = CLOCK;
static bool connecting = false;
static uint32_t connectStart = 0;
static bool scanning = false;

static void loadCreds(String& ssid, String& pass) {
  prefs.begin("wifi", true);
  ssid = prefs.getString("ssid", "");
  pass = prefs.getString("pass", "");
  prefs.end();
#ifdef WIFI_SSID
  if (!ssid.length() && String(WIFI_SSID) != "your-wifi-name") {  // compile-time default
    ssid = WIFI_SSID;
#ifdef WIFI_PASSWORD
    pass = WIFI_PASSWORD;
#endif
  }
#endif
}

static void saveCreds(const char* ssid, const char* pass) {
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

static void startScan() {
  WiFi.scanDelete();
  WiFi.scanNetworks(true);
  scanning = true;
  ui.setScanning(true);
}

static void collectScan() {
  int n = WiFi.scanComplete();
  if (n < 0) return;  // still running (or failed: -2, treated below)
  static NetEntry list[32];
  int count = 0;
  for (int i = 0; i < n && i < 40; i++) {
    String name = WiFi.SSID(i);
    if (!name.length()) continue;
    int dup = -1;
    for (int j = 0; j < count; j++) if (name == list[j].ssid) dup = j;
    if (dup >= 0) { if (WiFi.RSSI(i) > list[dup].rssi) list[dup].rssi = WiFi.RSSI(i); continue; }
    if (count >= 32) break;
    strlcpy(list[count].ssid, name.c_str(), sizeof list[count].ssid);
    list[count].rssi = WiFi.RSSI(i);
    list[count].secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    count++;
  }
  for (int i = 1; i < count; i++)  // insertion sort, strongest first
    for (int j = i; j > 0 && list[j].rssi > list[j - 1].rssi; j--) { NetEntry t = list[j]; list[j] = list[j - 1]; list[j - 1] = t; }
  WiFi.scanDelete();
  scanning = false;
  ui.setScanning(false);
  ui.setNetworks(list, count);
}

static void drawUi() { ui.draw(canvas); present(); }

static const char* resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "";
    case ESP_RST_SW: return "Last restart: software";
    case ESP_RST_PANIC: return "Last restart: CRASH (panic)";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "Last restart: CRASH (watchdog)";
    case ESP_RST_BROWNOUT: return "Last restart: low power (brownout)";
    case ESP_RST_EXT: return "Last restart: reset button";
    default: return "Last restart: other";
  }
}

static void enterSetup(bool canCancel) {
  mode = SETUP;
  ui.reset(canCancel);
  ui.setNote(resetName());
  startScan();
  drawUi();
}

static void beginConnect(const char* ssid, const char* pass) {
  WiFi.disconnect();
  WiFi.begin(ssid, pass);
  connecting = true;
  connectStart = millis();
}

static void setupLoop() {
  keepBacklightOn();
  static uint32_t lastScanPoll = 0;
  bool dirty = false;
  int x, y;
  static int lx = 0, ly = 0;
  int t = touchPoll(x, y);
  if (t == 1) { lx = x; ly = y; dirty |= ui.onTouch(x, y, true); }
  else if (t == 0) dirty |= ui.onTouch(lx, ly, false);

  if (ui.cancelRequested) { ui.cancelRequested = false; mode = CLOCK; return; }
  if (ui.rescanRequested) { ui.rescanRequested = false; startScan(); dirty = true; }
  if (ui.keyboardOpened) {  // a network was picked: stop scanning so the radio and PSRAM are quiet while typing
    ui.keyboardOpened = false;
    if (scanning) { WiFi.scanDelete(); scanning = false; ui.setScanning(false); }
  }
  if (ui.connectRequested) {
    ui.connectRequested = false;
    scanning = false;
    WiFi.scanDelete();
    char msg[80];
    snprintf(msg, sizeof msg, "Connecting to %s...", ui.ssid);
    ui.showBusy(msg);
    beginConnect(ui.ssid, ui.pass);
    dirty = true;
  }
  if (scanning && millis() - lastScanPoll > 300) {
    lastScanPoll = millis();
    if (WiFi.scanComplete() >= 0 || WiFi.scanComplete() == WIFI_SCAN_FAILED) {
      if (WiFi.scanComplete() == WIFI_SCAN_FAILED) { scanning = false; ui.setScanning(false); }
      else collectScan();
      dirty = true;
    }
  }
  if (connecting) {
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
      connecting = false;
      saveCreds(ui.ssid, ui.pass);
      mode = CLOCK;
      return;
    }
    if (millis() - connectStart > 20000 || st == WL_NO_SSID_AVAIL) {
      connecting = false;
      WiFi.disconnect();
      ui.showError(st == WL_NO_SSID_AVAIL ? "Network not found. Check the name." : "Could not connect. Check the password.");
      dirty = true;
    }
  }
  if (dirty) drawUi();
  delay(10);
}

void setup() {
  Serial.begin(115200);
  Serial.printf("Reset reason: %d\n", (int)esp_reset_reason());
  initDisplay();

  RenderState msg;
  Weather none;
  msg.weather = &none;
  msg.status = "Starting...";
  renderClock(canvas, msg);
  present();
  backlight(true);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  // Time is unknown until the first weather reply tells us the UTC offset; NTP starts as UTC meanwhile.
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  xTaskCreatePinnedToCore(weatherTask, "weather", 12288, nullptr, 1, nullptr, 0);

  String ssid, pass;
  loadCreds(ssid, pass);
  if (!ssid.length()) { enterSetup(false); return; }

  // Try the saved network for a while; fall back to the setup screen if it does not work.
  msg.status = "Connecting to WiFi...";
  renderClock(canvas, msg);
  present();
  WiFi.begin(ssid.c_str(), pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(200);
  if (WiFi.status() != WL_CONNECTED) enterSetup(false);
}

static uint32_t holdStart = 0;

void loop() {
  keepBacklightOn();
  if (mode == SETUP) { setupLoop(); return; }

  // Hold a finger on the screen for 2 seconds to open the WiFi setup.
  int tx, ty;
  int t = touchPoll(tx, ty);
  static int lastTx = 0, lastTy = 0;
  static bool saverManual = false;
  static uint32_t wakeUntil = 0;
  if (t == 1) { lastTx = tx; lastTy = ty; }
  if (t == 1 && !holdStart) holdStart = millis();
  bool tapped = false;
  if (t == 0 && holdStart && millis() - holdStart < 700) tapped = true;  // short touch = tap
  if (t == 0) holdStart = 0;
  if (holdStart && millis() - holdStart > 2000) { holdStart = 0; enterSetup(true); return; }

  static bool baseValid = false;
  static int baseMin = -1, lastSec = -1, lastMin = -1;
  static uint32_t baseMs = 0, secMs = 0, slideMs = 0, lastFrame = 0, hourMs = 0;
  static char curTime[5] = "", prevTime[5] = "";
  static int weatherKey = -1;
  static bool lastWifiOk = true;
  static WeatherFX fx;
  static bool fxAreaSet = false;
  if (!fxAreaSet) { fx.setArea(TILE_WEATHER.x, TILE_WEATHER.y, TILE_WEATHER.w, TILE_WEATHER.h); fxAreaSet = true; }
  static FxKind fxKind = FX_NONE;
  static bool fxDay = true, fxHeavy = false;

  struct tm tm_;
  bool haveTime = syncedOffset != INT32_MIN && getLocalTime(&tm_, 0);
  uint32_t now = millis();

  Weather w;
  portENTER_CRITICAL(&mux);
  w = shared;
  portEXIT_CRITICAL(&mux);
  bool wifiOk = WiFi.status() == WL_CONNECTED;

  RenderState s;
  s.weather = &w;
  s.imperial = IMPERIAL;
  if (haveTime) {
    s.hasTime = true;
    s.year = tm_.tm_year + 1900;
    s.hour = tm_.tm_hour; s.min = tm_.tm_min; s.sec = tm_.tm_sec;
    s.wday = tm_.tm_wday; s.mday = tm_.tm_mday; s.mon = tm_.tm_mon;
    if (tm_.tm_sec != lastSec) { lastSec = tm_.tm_sec; secMs = now; }
    if (tm_.tm_min != lastMin) {  // new minute: start the digit slide
      if (lastMin >= 0) { memcpy(prevTime, curTime, 5); slideMs = now; if (tm_.tm_min == 0) hourMs = now; }
      lastMin = tm_.tm_min;
      snprintf(curTime, sizeof curTime, "%02d%02d", tm_.tm_hour, tm_.tm_min);
    }
  }
  // Screensaver: tap the time tile to switch to a big dimmed clock (tap anywhere to leave).
  // It also turns itself on from 23:00 to 05:00 unless you woke the screen in the last 3 minutes.
  bool autoNight = haveTime && (tm_.tm_hour >= 23 || tm_.tm_hour < 5);
  bool saverOn = saverManual || (autoNight && (int32_t)(now - wakeUntil) > 0);
  if (tapped) {
    bool inTime = lastTx >= TILE_TIME.x && lastTx < TILE_TIME.x + TILE_TIME.w && lastTy >= TILE_TIME.y && lastTy < TILE_TIME.y + TILE_TIME.h;
    if (saverOn) { saverManual = false; wakeUntil = now + 180000; saverOn = false; }
    else if (inTime) { saverManual = true; saverOn = true; }
  }
  s.saver = saverOn;
  if (!wifiOk) s.status = "Connecting to WiFi...";

  // 1) base layer (sky, sun/moon, date, glass panel): about once a minute, or when something changes
  int wk = (w.valid ? 1 : 0) | (w.code << 1) | (renderIsDay(s) ? 1 << 8 : 0) | ((int)lroundf(w.temp) + 100) << 9 | (s.saver ? 1 << 20 : 0);
  bool due = !baseValid;
  if (haveTime && tm_.tm_min != baseMin && tm_.tm_sec >= 20) due = true;  // mid-minute, away from the slide
  if (wk != weatherKey || wifiOk != lastWifiOk) due = true;
  if (!skySettled() && now - baseMs >= 1000) due = true;
  if (!haveTime && now - baseMs >= 500) due = true;
  if (due) {
    s.snapSky = !baseValid;
    renderBase(staticCanvas, s);
    baseValid = true;
    baseMs = now;
    baseMin = haveTime ? tm_.tm_min : -1;
    weatherKey = wk;
    lastWifiOk = wifiOk;
    FxKind k = (w.valid && !s.status) ? fxKindOf(w.code) : FX_NONE;
    bool heavy = w.code == 65 || w.code == 75 || w.code == 82;
    bool dayNow = renderIsDay(s);
    if (k != fxKind || dayNow != fxDay || heavy != fxHeavy) {
      fxKind = k; fxDay = dayNow; fxHeavy = heavy;
      fx.configure(k, dayNow, heavy);
    }
  }

  // 2) every frame: copy the base, animate the weather over it, draw the clock digits on top
  if (!haveTime) {
    memcpy(frame, staticFrame, (size_t)H_RES * V_RES * 2);
    present();
    delay(300);
    return;
  }
  if (lastFrame && now - lastFrame < 33) { delay(2); return; }
  float dt = lastFrame ? (now - lastFrame) / 1000.f : 0.033f;
  lastFrame = now;
  memcpy(frame, staticFrame, (size_t)H_RES * V_RES * 2);
#ifndef DISABLE_ANIMATION
  if (!s.saver) { fx.update(dt); fx.draw(canvas); }
#endif
  memcpy(s.prevTime, prevTime, 5);
  s.slide = slideMs ? fminf((now - slideMs) / 550.f, 1.f) : 1.f;
  s.subsec = fminf((now - secMs) / 1000.f, 1.f);
  s.hourFx = hourMs ? fminf((now - hourMs) / 1600.f, 1.f) : 1.f;
  renderTime(canvas, s);
  present();
}

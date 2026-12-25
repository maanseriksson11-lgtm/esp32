// Weather clock for the Waveshare ESP32-S3-Touch-LCD-7B (1024x600 RGB panel).
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy include/secrets.example.h to include/secrets.h and set your WiFi name/password."
#endif

#include "gfx.h"
#include "render.h"
#include "weather.h"

#ifdef USE_IMPERIAL
static const bool IMPERIAL = true;
#else
static const bool IMPERIAL = false;
#endif

// ---- board definition (Waveshare ESP32-S3-Touch-LCD-7B) -----------------------------------------
static constexpr int H_RES = 1024, V_RES = 600;
// Panel timings. If the picture is shifted, shimmers or is blank, tune these first.
static constexpr uint32_t PCLK_HZ = 30 * 1000 * 1000;
static constexpr int HSYNC_PW = 20, HSYNC_BP = 140, HSYNC_FP = 160;
static constexpr int VSYNC_PW = 3, VSYNC_BP = 20, VSYNC_FP = 12;

static constexpr int PIN_DE = 5, PIN_VSYNC = 3, PIN_HSYNC = 46, PIN_PCLK = 7;
static constexpr int PIN_I2C_SDA = 8, PIN_I2C_SCL = 9;
// RGB565 data lines, LSB first: B3..B7, G2..G7, R3..R7
static constexpr int PIN_DATA[16] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};

// CH422G I/O expander drives reset + backlight.
static constexpr uint8_t CH422G_MODE = 0x24, CH422G_OUT = 0x38;
static constexpr uint8_t EXIO_TP_RST = 1 << 0, EXIO_BACKLIGHT = 1 << 1, EXIO_LCD_RST = 1 << 2, EXIO_SD_CS = 1 << 3;

static esp_lcd_panel_handle_t panel;
static uint16_t* frame;  // back buffer in PSRAM
static Canvas canvas;

static void ch422gWrite(uint8_t addr, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(v);
  Wire.endTransmission();
}

static void initDisplay() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  ch422gWrite(CH422G_MODE, 0x01);  // IO0..7 as outputs
  ch422gWrite(CH422G_OUT, EXIO_SD_CS);  // everything in reset, backlight off
  delay(20);
  ch422gWrite(CH422G_OUT, EXIO_SD_CS | EXIO_LCD_RST | EXIO_TP_RST);
  delay(50);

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
  cfg.bits_per_pixel = 16;
  cfg.num_fbs = 1;
  cfg.bounce_buffer_size_px = H_RES * 10;  // keeps the panel fed while WiFi/PSRAM are busy
  cfg.hsync_gpio_num = PIN_HSYNC;
  cfg.vsync_gpio_num = PIN_VSYNC;
  cfg.de_gpio_num = PIN_DE;
  cfg.pclk_gpio_num = PIN_PCLK;
  cfg.disp_gpio_num = -1;
  for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = PIN_DATA[i];
  cfg.flags.fb_in_psram = 1;
  ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&cfg, &panel));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel));

  frame = (uint16_t*)heap_caps_malloc((size_t)H_RES * V_RES * 2, MALLOC_CAP_SPIRAM);
  canvas = Canvas{frame, H_RES, V_RES};
}

static void backlight(bool on) {
  ch422gWrite(CH422G_OUT, EXIO_SD_CS | EXIO_LCD_RST | EXIO_TP_RST | (on ? EXIO_BACKLIGHT : 0));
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

void setup() {
  Serial.begin(115200);
  initDisplay();

  RenderState msg;
  Weather none;
  msg.weather = &none;
  msg.status = "CONNECTING TO WIFI...";
  renderClock(canvas, msg);
  present();
  backlight(true);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Time is unknown until the first weather reply tells us the UTC offset; NTP starts as UTC meanwhile.
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  xTaskCreatePinnedToCore(weatherTask, "weather", 12288, nullptr, 1, nullptr, 0);
}

void loop() {
  static int lastSec = -1;
  struct tm t;
  bool haveTime = syncedOffset != INT32_MIN && getLocalTime(&t, 0);
  if (haveTime && t.tm_sec == lastSec) { delay(20); return; }
  if (haveTime) lastSec = t.tm_sec;

  Weather w;
  portENTER_CRITICAL(&mux);
  w = shared;
  portEXIT_CRITICAL(&mux);

  RenderState s;
  s.weather = &w;
  s.imperial = IMPERIAL;
  if (haveTime) {
    s.hasTime = true;
    s.hour = t.tm_hour; s.min = t.tm_min; s.sec = t.tm_sec;
    s.wday = t.tm_wday; s.mday = t.tm_mday; s.mon = t.tm_mon;
  }
  if (WiFi.status() != WL_CONNECTED) s.status = "CONNECTING TO WIFI...";
  renderClock(canvas, s);
  present();
  if (!haveTime) delay(500);
}

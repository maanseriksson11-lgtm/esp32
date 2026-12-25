#include "weather.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Convert UTF-8 to what gfx text can draw: ASCII + accent marker bytes (1 = ring, 2 = diaeresis, 3 = acute).
static void sanitize(const char* in, char* out, size_t cap) {
  size_t n = 0;
  auto put = [&](char c) { if (n + 1 < cap) out[n++] = c; };
  for (const uint8_t* p = (const uint8_t*)in; *p; p++) {
    if (*p < 0x80) { put((char)*p); continue; }
    if (*p == 0xC3 && p[1]) {
      uint8_t c = *++p;
      switch (c) {
        case 0x85: case 0xA5: put(1); put('A'); break;                         // Å å
        case 0x84: case 0xA4: put(2); put('A'); break;                         // Ä ä
        case 0x96: case 0xB6: case 0x98: case 0xB8: put(2); put('O'); break;   // Ö ö Ø ø
        case 0x9C: case 0xBC: put(2); put('U'); break;                         // Ü ü
        case 0x89: case 0xA9: case 0x88: case 0xA8: put(3); put('E'); break;   // É é È è
        case 0x86: case 0xA6: put('A'); put('E'); break;                       // Æ æ
        default: put('?'); break;
      }
    } else {
      // skip other multi-byte sequences
      while ((p[1] & 0xC0) == 0x80) p++;
      put('?');
    }
  }
  out[n] = 0;
}

static bool getJson(const String& url, JsonDocument& doc) {
  WiFiClientSecure client;
  client.setInsecure();  // public, non-sensitive data; avoids shipping a CA bundle
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = false;
  if (code == 200) ok = !deserializeJson(doc, http.getStream());
  else Serial.printf("HTTP %d for %s\n", code, url.c_str());
  http.end();
  return ok;
}

static bool locate(Weather& w) {
#if defined(LOCATION_LAT) && defined(LOCATION_LON)
  w.lat = LOCATION_LAT;
  w.lon = LOCATION_LON;
#ifdef LOCATION_NAME
  sanitize(LOCATION_NAME, w.city, sizeof w.city);
#else
  strcpy(w.city, "");
#endif
  w.hasLocation = true;
  return true;
#else
  JsonDocument doc;
  if (!getJson("https://ipwho.is/?fields=success,city,latitude,longitude", doc)) return false;
  if (!(doc["success"] | false)) return false;
  w.lat = doc["latitude"] | 0.0f;
  w.lon = doc["longitude"] | 0.0f;
  sanitize(doc["city"] | "", w.city, sizeof w.city);
  w.hasLocation = true;
  Serial.printf("Location: %s (%.3f, %.3f)\n", w.city, w.lat, w.lon);
  return true;
#endif
}

bool weatherUpdate(Weather& w, bool imperial) {
  if (!w.hasLocation && !locate(w)) return false;

  String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(w.lat, 4) +
               "&longitude=" + String(w.lon, 4) +
               "&current=temperature_2m,apparent_temperature,relative_humidity_2m,is_day,weather_code,wind_speed_10m"
               "&timezone=auto";
  if (imperial) url += "&temperature_unit=fahrenheit&wind_speed_unit=mph";
  JsonDocument doc;
  if (!getJson(url, doc)) return false;
  JsonObject cur = doc["current"];
  if (cur.isNull()) return false;
  w.temp = cur["temperature_2m"] | 0.0f;
  w.feels = cur["apparent_temperature"] | w.temp;
  w.humidity = cur["relative_humidity_2m"] | 0;
  w.wind = cur["wind_speed_10m"] | 0.0f;
  w.code = cur["weather_code"] | 0;
  w.isDay = (cur["is_day"] | 1) == 1;
  w.utcOffset = doc["utc_offset_seconds"] | 0;
  w.valid = true;
  Serial.printf("Weather: %.1f code %d day %d offset %d\n", w.temp, w.code, w.isDay, w.utcOffset);
  return true;
}

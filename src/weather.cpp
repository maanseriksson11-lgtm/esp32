#include "weather.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#if __has_include("secrets.h")
#include "secrets.h"
#endif

static void sanitize(const char* in, char* out, size_t cap) {  // plain bounded copy (fonts handle UTF-8)
  strlcpy(out, in, cap);
  size_t n = strlen(out);  // don't leave a cut-off multi-byte character at the end
  while (n && ((uint8_t)out[n - 1] & 0xC0) == 0x80) n--;
  if (n && (uint8_t)out[n - 1] >= 0xC0) n--;
  if (n < strlen(out) && strlen(in) >= cap - 1) out[n] = 0;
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
               "&current=temperature_2m,apparent_temperature,relative_humidity_2m,is_day,weather_code,wind_speed_10m,wind_direction_10m"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset&forecast_days=5&minutely_15=precipitation&forecast_minutely_15=52&timezone=auto";
  if (imperial) url += "&temperature_unit=fahrenheit&wind_speed_unit=mph";
  JsonDocument doc;
  if (!getJson(url, doc)) return false;
  JsonObject cur = doc["current"];
  if (cur.isNull()) return false;
  w.temp = cur["temperature_2m"] | 0.0f;
  w.feels = cur["apparent_temperature"] | w.temp;
  w.humidity = cur["relative_humidity_2m"] | 0;
  w.wind = cur["wind_speed_10m"] | 0.0f;
  w.windDir = cur["wind_direction_10m"] | 0;
  w.code = cur["weather_code"] | 0;
  w.isDay = (cur["is_day"] | 1) == 1;
  auto parseMin = [](const char* iso) {  // "2026-12-25T08:41"
    return (iso && strlen(iso) >= 16) ? atoi(iso + 11) * 60 + atoi(iso + 14) : -1;
  };
  w.sunrise = parseMin(doc["daily"]["sunrise"][0] | (const char*)nullptr);
  w.sunset = parseMin(doc["daily"]["sunset"][0] | (const char*)nullptr);
  JsonObject daily = doc["daily"];
  w.fcount = 0;
  for (int i = 0; i < 5 && !daily["weather_code"][i].isNull(); i++) {
    w.fday[i].code = daily["weather_code"][i] | 0;
    w.fday[i].hi = daily["temperature_2m_max"][i] | 0.0f;
    w.fday[i].lo = daily["temperature_2m_min"][i] | 0.0f;
    w.fcount = i + 1;
  }
  {  // precipitation outlook from the 15-minute series (each value is the sum of the preceding 15 min)
    JsonArray mt = doc["minutely_15"]["time"], mp = doc["minutely_15"]["precipitation"];
    const char* now = cur["time"] | (const char*)nullptr;
    int n = mt.size();
    w.rainState = 0;
    if (now && n > 2 && mp.size() == (size_t)n) {
      int idx = 0;
      for (int i = 0; i < n; i++) if (strcmp(mt[i] | "", now) <= 0) idx = i;
      int curMin = parseMin(now), slotMin = parseMin(mt[idx] | (const char*)nullptr);
      int into = (curMin >= 0 && slotMin >= 0) ? (curMin - slotMin + 1440) % 1440 : 0;
      if (into > 15) into = 0;
      w.rainFetchMin = curMin;
      w.rainIsSnow = w.temp <= 0.5f;
      auto wet = [&](int j) { return (mp[j] | 0.0f) >= 0.1f; };
      int j0 = idx + 1;
      if (j0 < n) {
        if (wet(j0)) {  // raining now: when does it stop?
          w.rainState = 3; w.rainIn = -1;
          for (int j = j0; j < n; j++) if (!wet(j)) { w.rainIn = (j - 1 - idx) * 15 - into; break; }
        } else {
          w.rainState = 1;
          for (int j = j0; j < n; j++) if (wet(j)) { w.rainState = 2; w.rainIn = (j - 1 - idx) * 15 - into; break; }
        }
        if (w.rainIn < 1 && w.rainState != 1 && w.rainIn != -1) w.rainIn = 1;
      }
    }
  }
  w.utcOffset = doc["utc_offset_seconds"] | 0;
  w.valid = true;
  Serial.printf("Weather: %.1f code %d day %d offset %d\n", w.temp, w.code, w.isDay, w.utcOffset);
  return true;
}

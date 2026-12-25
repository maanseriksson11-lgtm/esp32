#pragma once
#include <stdint.h>

struct Weather {
  bool valid = false;       // have we ever received weather?
  bool hasLocation = false;
  float lat = 0, lon = 0;
  char city[40] = "";       // upper-case-able, accents encoded for gfx text (bytes 1..3)
  float temp = 0, feels = 0, wind = 0;  // already converted to display units
  int humidity = 0;
  int code = 0;             // WMO weather code
  bool isDay = true;
  int utcOffset = 0;        // seconds, from Open-Meteo (DST aware at time of fetch)
};

// WMO weather interpretation code -> short English label
inline const char* weatherLabel(int c) {
  switch (c) {
    case 0: return "CLEAR SKY";
    case 1: return "MOSTLY CLEAR";
    case 2: return "PARTLY CLOUDY";
    case 3: return "OVERCAST";
    case 45: case 48: return "FOG";
    case 51: case 53: case 55: return "DRIZZLE";
    case 56: case 57: return "FREEZING DRIZZLE";
    case 61: return "LIGHT RAIN";
    case 63: return "RAIN";
    case 65: return "HEAVY RAIN";
    case 66: case 67: return "FREEZING RAIN";
    case 71: return "LIGHT SNOW";
    case 73: return "SNOW";
    case 75: return "HEAVY SNOW";
    case 77: return "SNOW GRAINS";
    case 80: case 81: return "SHOWERS";
    case 82: return "HEAVY SHOWERS";
    case 85: case 86: return "SNOW SHOWERS";
    case 95: return "THUNDERSTORM";
    case 96: case 99: return "THUNDER + HAIL";
    default: return "UNKNOWN";
  }
}

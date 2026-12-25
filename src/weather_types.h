#pragma once
#include <stdint.h>

struct Weather {
  bool valid = false;       // have we ever received weather?
  bool hasLocation = false;
  float lat = 0, lon = 0;
  char city[48] = "";       // UTF-8
  float temp = 0, feels = 0, wind = 0;  // already converted to display units
  int humidity = 0;
  int code = 0;             // WMO weather code
  bool isDay = true;
  int sunrise = -1, sunset = -1;  // minutes after local midnight, -1 = unknown
  int windDir = 0;          // degrees the wind comes FROM
  int fcount = 0;           // number of forecast days (today first)
  struct Day { int code = 0; float hi = 0, lo = 0; } fday[5];
  // Precipitation outlook (next 12 h): 0 unknown, 1 dry, 2 starts in rainIn min, 3 raining now (stops in rainIn min, -1 = not within 12 h)
  int rainState = 0, rainIn = 0, rainFetchMin = 0;
  bool rainIsSnow = false;
  int utcOffset = 0;        // seconds, from Open-Meteo (DST aware at time of fetch)
};

// WMO weather interpretation code -> short English label
inline const char* weatherLabel(int c) {
  switch (c) {
    case 0: return "Clear sky";
    case 1: return "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Overcast";
    case 45: case 48: return "Fog";
    case 51: case 53: case 55: return "Drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: case 67: return "Freezing rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: case 81: return "Showers";
    case 82: return "Heavy showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Thunder and hail";
    default: return "Unknown";
  }
}

// Swedish version of the labels
inline const char* weatherLabelSv(int c) {
  switch (c) {
    case 0: return "Klart";
    case 1: return "Mest klart";
    case 2: return "Delvis molnigt";
    case 3: return "Mulet";
    case 45: case 48: return "Dimma";
    case 51: case 53: case 55: return "Duggregn";
    case 56: case 57: return "Isigt duggregn";
    case 61: return "Lätt regn";
    case 63: return "Regn";
    case 65: return "Kraftigt regn";
    case 66: case 67: return "Underkylt regn";
    case 71: return "Lätt snöfall";
    case 73: return "Snö";
    case 75: return "Kraftigt snöfall";
    case 77: return "Snökorn";
    case 80: case 81: return "Regnskurar";
    case 82: return "Kraftiga skurar";
    case 85: case 86: return "Snöbyar";
    case 95: return "Åska";
    case 96: case 99: return "Åska och hagel";
    default: return "Okänt";
  }
}

#pragma once
#include "weather_types.h"

// Looks up the location from the public IP (once, unless fixed in secrets.h) and fetches current
// conditions from Open-Meteo. Needs WiFi. Returns true on success.
bool weatherUpdate(Weather& w, bool imperial);

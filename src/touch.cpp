#include "touch.h"
#include <Arduino.h>
#include <Wire.h>

static uint8_t addr = 0x14;

static bool readReg(uint16_t reg, uint8_t* buf, int n) {
  Wire.beginTransmission(addr);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)addr, n) != n) return false;
  for (int i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

static void writeReg(uint16_t reg, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  Wire.write(v);
  Wire.endTransmission();
}

bool touchBegin() {
  const uint8_t candidates[] = {0x14, 0x5D};
  for (uint8_t a : candidates) {
    addr = a;
    uint8_t id[4];
    if (readReg(0x8140, id, 4) && id[0] == '9') {  // product id "911"
      Serial.printf("GT911 found at 0x%02X\n", a);
      return true;
    }
  }
  Serial.println("GT911 touch controller not found");
  return false;
}

int touchPoll(int& x, int& y) {
  uint8_t st;
  if (!readReg(0x814E, &st, 1) || !(st & 0x80)) return -1;
  int n = st & 0x0F;
  int result = 0;
  if (n > 0) {
    uint8_t p[6];
    if (readReg(0x814F, p, 6)) {
      x = p[1] | (p[2] << 8);
      y = p[3] | (p[4] << 8);
      result = 1;
    }
  }
  writeReg(0x814E, 0);  // acknowledge
  return result;
}

#pragma once
// GT911 capacitive touch controller (Waveshare ESP32-S3-Touch-LCD-7B), I2C already started.
bool touchBegin();
// Returns 1 = finger down (x,y set), 0 = finger lifted, -1 = nothing new.
int touchPoll(int& x, int& y);

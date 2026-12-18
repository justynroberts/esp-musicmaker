// MIT License - Copyright (c) fintonlabs.com
// Pins for the Waveshare ESP32-S3-Touch-LCD-2.8 (V2 = CST3530 touch)
#pragma once
constexpr int LCD_MOSI = 45, LCD_SCLK = 40, LCD_CS = 42, LCD_DC = 41, LCD_RST = 39, LCD_BL = 5;
constexpr int TP_SDA = 1, TP_SCL = 3, TP_INT = 4, TP_RST = 2;
constexpr int I2S_BCK = 48, I2S_LRCK = 38, I2S_DATA = 47;
constexpr int PWR_KEY = 6, PWR_HOLD = 7;  // key reads low when pressed; hold keeps battery power on
constexpr int SCREEN_W = 320, SCREEN_H = 240;
constexpr int IMU_SDA = 11, IMU_SCL = 10, BAT_ADC = 8;  // the motion sensor and the clock chip share this bus
constexpr int SD_MISO = 16, SD_MOSI = 17, SD_SCK = 14, SD_CS = 21;

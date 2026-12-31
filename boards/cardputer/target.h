// What esp32_platform.* and the diagnostics need from a board, for the
// original M5Stack Cardputer: it has no LoRa radio and no GPS of its own (the
// MeshCore companion node it drives over Bluetooth has them), so the names a
// MeshCore variant would supply are small stand-ins.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "cardputer_board.h"

// No receiver: never enabled, never a fix.
struct NoSensors {
  const char* getSettingByKey(const char*) { return nullptr; }
  bool setSettingValue(const char*, const char*) { return false; }
};
struct NoGps {
  bool isValid() const { return false; }
  long satellitesCount() const { return 0; }
  long getLatitude() const { return 0; }
  long getLongitude() const { return 0; }
  long getAltitude() const { return 0; }
  long getTimestamp() const { return 0; }
};

extern CardputerBoard board;
extern NoSensors sensors;
extern NoGps gps;
extern SPIClass loraSpi;   // the SD card's bus (named as esp32_platform.cpp expects)

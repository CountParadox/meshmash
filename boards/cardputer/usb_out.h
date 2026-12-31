// What the board prints over its USB cable, written straight to the USB
// port. The Arduino core's Serial (2.0.17) queues it for an interrupt that
// can lose part of it, or leave it waiting until more is printed, when the
// port looks unplugged for a moment (as a change of CPU speed makes it look)
// or when a line's last packet is a full one. Input still comes from Serial.
// Used from the main task only.
#pragma once
#include <Arduino.h>

class UsbOut : public Print {
public:
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override;
  using Print::write;
  // Ends the answer: what is left goes out now, as a short packet, which is
  // what makes the computer hand it over.
  void send();

private:
  bool room();
  void packet();
  uint8_t _buf[64];
  uint8_t _n = 0;
  bool _full = false;   // the last packet was a full one
  bool _gone = false;   // nobody is listening: don't wait for them again
};

extern UsbOut usb;

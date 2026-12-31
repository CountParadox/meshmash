#include "usb_out.h"
#include <hal/usb_serial_jtag_ll.h>

UsbOut usb;

// Room for a packet: the computer has picked up the last one. It does so
// within a millisecond or two if a program has the port open.
bool UsbOut::room() {
  if (usb_serial_jtag_ll_txfifo_writable()) {
    _gone = false;
    return true;
  }
  if (_gone) return false;
  for (uint32_t t = millis(); millis() - t < 150;) {
    if (usb_serial_jtag_ll_txfifo_writable()) return true;
    delay(1);
  }
  _gone = true;
  return false;
}

void UsbOut::packet() {
  if (room()) {
    usb_serial_jtag_ll_write_txfifo(_buf, _n);
    usb_serial_jtag_ll_txfifo_flush();
    _full = _n == sizeof _buf;
  }
  _n = 0;
}

size_t UsbOut::write(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) {
    _buf[_n++] = p[i];
    if (_n == sizeof _buf) packet();
  }
  if (n && p[n - 1] == '\n') send();
  return n;
}

void UsbOut::send() {
  if (_n) packet();
  else if (_full && room()) usb_serial_jtag_ll_txfifo_flush();   // an empty one
  _full = false;
}

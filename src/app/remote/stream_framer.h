// MeshCore's companion protocol over a byte stream (Wi-Fi/TCP, port 5000 on
// stock companion firmware): each frame has '<' (to the node) or '>' (from
// it) and a 16-bit little-endian length in front. Plain C++, no Arduino.
#pragma once
#include <stdint.h>
#include <string.h>
#include "app/remote/companion_proto.h"

namespace app {

class StreamFramer {
public:
  static constexpr int HEADER = 3;

  // `out` holds HEADER + len bytes; returns how many to write.
  static int wrap(uint8_t* out, const uint8_t* frame, int len) {
    out[0] = '<';
    out[1] = (uint8_t)(len & 0xFF);
    out[2] = (uint8_t)(len >> 8);
    memcpy(out + HEADER, frame, len);
    return HEADER + len;
  }

  void reset() { _hdr = _got = _len = 0; _bad = false; }
  // The other end speaks something else: it sent what cannot be a header.
  bool bad() const { return _bad; }

  // Take bytes from `in`; stops after the byte that completes a frame, which
  // is then in frame()/frameLen(). Returns the bytes used.
  int feed(const uint8_t* in, int n, bool& complete) {
    complete = false;
    for (int i = 0; i < n; i++) {
      uint8_t c = in[i];
      if (_hdr < HEADER) {
        if (_hdr == 0) {
          if (c != '>') { _bad = true; return n; }
          _got = _len = 0;
        } else {
          _len |= (int)c << (8 * (_hdr - 1));
        }
        if (++_hdr == HEADER && _len == 0) _hdr = 0;   // empty: nothing follows
        continue;
      }
      if (_got < cp::MAX_FRAME) _buf[_got] = c;
      if (++_got == _len) {
        _hdr = 0;
        if (_len <= cp::MAX_FRAME) {   // longer than any frame of ours: skipped
          complete = true;
          return i + 1;
        }
      }
    }
    return n;
  }
  const uint8_t* frame() const { return _buf; }
  int frameLen() const { return _len; }

private:
  uint8_t _buf[cp::MAX_FRAME];
  int _hdr = 0, _got = 0, _len = 0;
  bool _bad = false;
};

// "192.168.1.20", "node.local", "192.168.1.20:5000": host and port of what
// was typed; false if it can't be an address.
inline bool parseHost(const char* s, char* host, int n, uint16_t& port) {
  port = 5000;
  int len = 0;
  for (; s[len] && s[len] != ':'; len++) {
    char c = s[len];
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_';
    if (!ok || len + 1 >= n) return false;
    host[len] = c;
  }
  host[len] = 0;
  if (!len || host[0] == '.' || host[len - 1] == '.') return false;
  if (!s[len]) return true;
  uint32_t p = 0;
  const char* d = s + len + 1;
  if (!*d) return false;
  for (; *d; d++) {
    if (*d < '0' || *d > '9' || (p = p * 10 + (uint32_t)(*d - '0')) > 65535) return false;
  }
  port = (uint16_t)p;
  return p != 0;
}

}  // namespace app

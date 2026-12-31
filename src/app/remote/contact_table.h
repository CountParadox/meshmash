// A companion node's contacts, as many as it can hold (350 on some): kept
// small, because boards without PSRAM hold them all. A contact frame has room
// for a 64-byte route and nearly every route is a few bytes: short ones are
// stored in place, a long one gets a block of its own. Plain C++, no Arduino.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "app/remote/companion_proto.h"

namespace app {

class ContactTable {
public:
  struct Entry {
    uint8_t key[cp::KEY];
    uint8_t type, flags, outPathLen;
    bool longRoute;
    char name[32];
    uint32_t lastAdvert;
    int32_t lat, lon;
    uint32_t lastmod;
    static constexpr int SHORT = 12;
    union {
      uint8_t route[SHORT];
      uint8_t* block;          // cp::MAX_PATH bytes
    };
  };

  ~ContactTable() { free(_e), _e = nullptr; }
  // Room for `max`, emptied. false: no memory (then it holds none).
  bool alloc(int max) {
    clear();
    ::free(_e);
    _e = (Entry*)calloc(max, sizeof(Entry));
    _max = _e ? max : 0;
    return _e;
  }
  void clear() { while (_n) dropRoute(_e[--_n]); }
  int count() const { return _n; }
  int max() const { return _max; }
  const Entry& operator[](int i) const { return _e[i]; }
  Entry& operator[](int i) { return _e[i]; }

  // Over contact i, or at the end with i == count(). false: full.
  bool set(int i, const cp::Contact& c) {
    if (i < 0 || i > _n || i >= _max) return false;
    if (i == _n) { memset(&_e[i], 0, sizeof(Entry)); _n++; }
    Entry& e = _e[i];
    memcpy(e.key, c.key, sizeof e.key);
    e.type = c.type;
    e.flags = c.flags;
    memcpy(e.name, c.name, sizeof e.name);
    e.lastAdvert = c.lastAdvert;
    e.lat = c.lat;
    e.lon = c.lon;
    e.lastmod = c.lastmod;
    int n = routeBytes(c.outPathLen);
    if (n > Entry::SHORT && !e.longRoute) {
      uint8_t* b = (uint8_t*)malloc(cp::MAX_PATH);
      if (b) { e.block = b; e.longRoute = true; }
    } else if (n <= Entry::SHORT) {
      dropRoute(e);
    }
    e.outPathLen = c.outPathLen;
    if (n > Entry::SHORT && !e.longRoute) e.outPathLen = 0xFF;   // no memory for it: as if not known
    else memcpy(e.longRoute ? e.block : e.route, c.outPath, n);
    return true;
  }
  void get(int i, cp::Contact& c) const {
    const Entry& e = _e[i];
    memset(&c, 0, sizeof c);
    memcpy(c.key, e.key, sizeof c.key);
    c.type = e.type;
    c.flags = e.flags;
    memcpy(c.name, e.name, sizeof c.name);
    c.lastAdvert = e.lastAdvert;
    c.lat = e.lat;
    c.lon = e.lon;
    c.lastmod = e.lastmod;
    c.outPathLen = e.outPathLen;
    memcpy(c.outPath, e.longRoute ? e.block : e.route, routeBytes(e.outPathLen));
  }
  void erase(int i) {
    if (i < 0 || i >= _n) return;
    dropRoute(_e[i]);
    memmove(&_e[i], &_e[i + 1], sizeof(Entry) * (_n - i - 1));
    _n--;
  }

  // 0xFF: no route known; else hops in the low six bits, bytes per hop - 1 above.
  static int routeBytes(uint8_t len) {
    int n = len == 0xFF ? 0 : (len & 63) * ((len >> 6) + 1);
    return n > cp::MAX_PATH ? cp::MAX_PATH : n;
  }

private:
  static void dropRoute(Entry& e) {
    if (e.longRoute) ::free(e.block);
    e.longRoute = false;
    e.block = nullptr;
  }
  void free(Entry* e) { clear(); ::free(e); }
  Entry* _e = nullptr;
  int _n = 0, _max = 0;
};

}  // namespace app

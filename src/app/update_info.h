// Firmware updates over Wi-Fi: what an image says about itself, and the short
// text file that says which update there is. Plain C++, no Arduino.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace app {

// Sits at a fixed place in the .bin (the linker puts it right behind IDF's own
// description), so that an image for another board, or a page saying "not
// found", is turned down before anything is written.
struct BuildInfo {
  static constexpr uint8_t FLITE = 2;
  static constexpr uint32_t OFFSET = 288;   // image header 24, segment header 8, esp_app_desc_t 256
  char magic[8];       // "MCBUILD1"
  char board[20];
  uint16_t build;
  uint8_t voice;       // FLITE. Test build 9 also came with espeak-ng (1), and could come with none (0)
  uint8_t spare[33];
};
static_assert(sizeof(BuildInfo) == 64, "read from images already out there");
constexpr const char* BUILD_MAGIC = "MCBUILD1";

inline bool readBuildInfo(const uint8_t* head, size_t n, BuildInfo& out) {
  if (n < BuildInfo::OFFSET + sizeof out || head[0] != 0xE9) return false;   // ESP image magic
  memcpy(&out, head + BuildInfo::OFFSET, sizeof out);
  out.board[sizeof out.board - 1] = 0;
  return !memcmp(out.magic, BUILD_MAGIC, sizeof out.magic);
}

// "key=value" lines:
//   board=cardputer-original   build=9   size=3100000
//   sha256=<64 hex digits>     file=<name>   tag=<release, GitHub only>
// and voice=flite, which test build 9 wants to see: without it, it would turn the image down.
struct UpdateOffer {
  char board[20], tag[48], file[64];
  uint16_t build;
  uint32_t size;
  uint8_t sha256[32];
};

// A name that can stand in an address as it is, and goes nowhere else.
inline bool plainName(const char* s) {
  if (!*s || strstr(s, "..")) return false;
  for (; *s; s++)
    if (!isalnum((uint8_t)*s) && !strchr("._-", *s)) return false;
  return true;
}

// nullptr if it can be used, else what is wrong with it.
inline const char* parseOffer(const char* text, const char* board, uint32_t maxSize, bool needTag, UpdateOffer& o) {
  memset(&o, 0, sizeof o);
  bool sum = false;
  for (const char* p = text; *p;) {
    const char* end = strchr(p, '\n');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    char line[128];
    if (len < sizeof line) {
      memcpy(line, p, len);
      line[len] = 0;
      while (len && isspace((uint8_t)line[len - 1])) line[--len] = 0;
      char* v = strchr(line, '=');
      if (v && line[0] != '#') {
        *v++ = 0;
        if (!strcmp(line, "board")) snprintf(o.board, sizeof o.board, "%s", v);
        else if (!strcmp(line, "tag") && strlen(v) < sizeof o.tag) strcpy(o.tag, v);
        else if (!strcmp(line, "file") && strlen(v) < sizeof o.file) strcpy(o.file, v);
        else if (!strcmp(line, "build")) o.build = (uint16_t)strtoul(v, nullptr, 10);
        else if (!strcmp(line, "size")) o.size = (uint32_t)strtoul(v, nullptr, 10);
        else if (!strcmp(line, "sha256") && strlen(v) == 64) {
          sum = true;
          for (int i = 0; i < 32; i++) {
            if (!isxdigit((uint8_t)v[2 * i]) || !isxdigit((uint8_t)v[2 * i + 1])) { sum = false; break; }
            char h[3] = {v[2 * i], v[2 * i + 1], 0};
            o.sha256[i] = (uint8_t)strtoul(h, nullptr, 16);
          }
        }
      }
    }
    p += end ? (size_t)(end - p) + 1 : strlen(p);
  }
  if (!o.board[0]) return "No update file there";
  if (strcmp(o.board, board)) return "That update is for another device";
  if (!o.build || !sum || !plainName(o.file) || (needTag && !plainName(o.tag))) return "The update file is damaged";
  if (o.size < 65536 || o.size > maxSize) return "That update doesn't fit";
  return nullptr;
}

// What someone types as the update's place, as the start of an address:
// "192.168.1.5:8000" is "http://192.168.1.5:8000". No name and password, no query.
inline bool updateBase(const char* typed, char* out, size_t n) {
  while (*typed == ' ') typed++;
  const char* rest = typed;
  const char* scheme = "http://";
  if (!strncasecmp(rest, "http://", 7)) rest += 7;
  else if (!strncasecmp(rest, "https://", 8)) { rest += 8; scheme = "https://"; }
  size_t len = strlen(rest);
  while (len && (rest[len - 1] == '/' || rest[len - 1] == ' ')) len--;
  if (!len || strlen(scheme) + len >= n || !isalnum((uint8_t)rest[0])) return false;
  for (size_t i = 0; i < len; i++)
    if (!isalnum((uint8_t)rest[i]) && !strchr("._-:/~", rest[i])) return false;
  snprintf(out, n, "%s%.*s", scheme, (int)len, rest);
  return true;
}

}  // namespace app

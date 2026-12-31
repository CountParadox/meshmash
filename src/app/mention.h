// Whether a channel message calls someone by name: "@[Name]" as the MeshCore
// apps write it (some cut a long name short), or a typed "@Name". Plain C++.
#pragma once
#include <string.h>

namespace app {

inline bool mentions(const char* text, const char* name) {
  auto low = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
  const size_t n = strlen(name);
  if (!n) return false;
  for (const char* p = strchr(text, '@'); p; p = strchr(p + 1, '@')) {
    const char* s = p + 1;
    const bool bracket = *s == '[';
    if (bracket) s++;
    size_t i = 0;
    while (i < n && s[i] && low(s[i]) == low(name[i])) i++;
    if (bracket) {
      if ((s[i] == ']' || !s[i]) && (i == n || i >= 16)) return true;   // whole, or cut short
    } else if (i == n) {
      unsigned char c = (unsigned char)s[i];   // "@Sam" is not "@Samuel"
      if (!((c >= '0' && c <= '9') || (low((char)c) >= 'a' && low((char)c) <= 'z') || c == '_' || c >= 0x80)) return true;
    }
  }
  return false;
}

}  // namespace app

#include "ui/speech.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "ui/gfx/utf8.h"

namespace ui {

void clipId(const model::Contact& c, char out[16]) {
  for (int i = 0; i < 6; i++) snprintf(out + i * 2, 3, "%02x", c.key[i]);
}

namespace {

// Letters of the scripts the voice knows something about: Latin and its
// accents, Greek, Cyrillic. Symbols, arrows and emoji are not words.
bool sayLetter(uint32_t cp) {
  return (cp >= 0xC0 && cp <= 0x24F && cp != 0xD7 && cp != 0xF7) || (cp >= 0x370 && cp <= 0x52F);
}

// N0CALL, 2E0ABC, KI5XYZ/P's first part: one or two characters of prefix, a
// digit, one to four letters, and at least one letter in front.
bool isCallsign(const char* w, int len) {
  if (len < 4 || len > 7) return false;
  for (int i = 0; i < len; i++)
    if (!isupper((unsigned char)w[i]) && !isdigit((unsigned char)w[i])) return false;
  int last = -1;
  for (int i = 0; i < len; i++)
    if (isdigit((unsigned char)w[i])) last = i;
  int tail = len - 1 - last;
  if (last < 1 || last > 3 || tail < 1 || tail > 4) return false;
  int letters = 0, digits = 0;
  for (int i = 0; i < last; i++) (isdigit((unsigned char)w[i]) ? digits : letters)++;
  return letters >= 1 && digits <= 1;
}

struct Out {
  char* p;
  int n, len = 0;
  void put(const char* s, int k) {
    if (len + k >= n) return;
    memcpy(p + len, s, k);
    len += k;
    p[len] = 0;
  }
  void put(const char* s) { put(s, (int)strlen(s)); }
  void space() { if (len && p[len - 1] != ' ') put(" ", 1); }
};

bool startsWith(const char* s, const char* what) {
  for (; *what; s++, what++)
    if (tolower((unsigned char)*s) != *what) return false;
  return true;
}

}  // namespace

void speakable(char* out, int n, const char* in) {
  Out o{out, n};
  if (n > 0) out[0] = 0;
  const char* p = in;
  char lastPunct = 0;
  while (*p) {
    unsigned char c = (unsigned char)*p;
    if (startsWith(p, "http://") || startsWith(p, "https://") || startsWith(p, "www.") || startsWith(p, "meshcore://")) {
      while (*p && !isspace((unsigned char)*p)) p++;
      o.space();
      o.put("link ");
      lastPunct = 0;
      continue;
    }
    if (p[0] == '@' && p[1] == '[') {   // a mention: just the name
      p += 2;
      o.space();
      continue;
    }
    if (isalnum(c)) {
      const char* w = p;
      while (isalnum((unsigned char)*p)) p++;
      int len = (int)(p - w);
      if (isCallsign(w, len)) {
        o.space();
        for (int i = 0; i < len; i++) { o.put(w + i, 1); o.put(" ", 1); }
      } else {
        o.put(w, len);
      }
      lastPunct = 0;
      continue;
    }
    if (c >= 0x80) {
      const char* q = p;
      uint32_t cp = utf8Next(&q);
      if (sayLetter(cp)) { o.put(p, (int)(q - p)); lastPunct = 0; }
      else if (cp == 0x2019) o.put("'", 1);                       // don’t
      else if (cp == 0x2013 || cp == 0x2014 || cp == 0x2026) { if (o.len && lastPunct != ',') o.put(",", 1); o.space(); lastPunct = ','; }
      else if (cp == 0xB0) o.put(" degrees ");
      else o.space();
      p = q;
      continue;
    }
    p++;
    switch (c) {
      case '.': case ',': case '!': case '?': case ':': case ';':
        // Once, however often it is typed; kept inside numbers and times (7:30, 915.075).
        if (c != lastPunct && o.len) {
          while (o.len && out[o.len - 1] == ' ') out[--o.len] = 0;   // "*really*?"
          o.put((const char*)&c, 1);
        }
        lastPunct = (char)c;
        break;
      case '\'': case '-': case '+': case '%': case '$': case '=': o.put((const char*)&c, 1); break;
      case '&': o.space(); o.put("and "); break;
      case '@': o.space(); o.put("at "); break;
      case '/': o.put(isdigit((unsigned char)*p) ? "/" : " "); break;
      default: o.space();   // brackets, quotes, stars, hashes, line ends
    }
  }
  while (o.len && out[o.len - 1] == ' ') out[--o.len] = 0;
}

namespace {

bool contactNamed(const model::MeshModel& m, const char* name, model::Contact& c) {
  for (int i = 0, n = m.contactCount(); i < n; i++)
    if (m.contact(i, c) && !strcmp(c.name, name)) return true;
  return false;
}

void who(Spoken& s, const model::MeshModel& m, const char* name) {
  model::Contact c;
  if (contactNamed(m, name, c)) clipId(c, s.clip);
  speakable(s.name, sizeof s.name, name);
  if (!s.name[0]) snprintf(s.name, sizeof s.name, "someone");   // all emoji
}

void addText(Spoken& s, const char* text) {
  int at = (int)strlen(s.after);
  speakable(s.after + at, (int)sizeof s.after - at, text);
}

}  // namespace

void spokenPreview(Spoken& s, const model::MeshModel& m, const model::Thread& t, const char* text, bool whole) {
  if (t.id.kind == model::ThreadKind::Direct && t.type != model::NodeType::Room) {
    snprintf(s.before, sizeof s.before, "Message from");
    who(s, m, t.title);
    snprintf(s.after, sizeof s.after, ". ");
    if (whole) addText(s, text);
    return;
  }
  // "Sender: text" in a channel or a room.
  char sender[model::NAME_LEN] = {}, place[model::NAME_LEN + 8];
  const char* colon = strstr(text, ": ");
  if (colon && colon - text < (int)sizeof sender) {
    memcpy(sender, text, colon - text);
    text = colon + 2;
  }
  speakable(place, sizeof place, t.title);
  if (sender[0]) {
    who(s, m, sender);
    snprintf(s.after, sizeof s.after, ", in %s. ", place);
  } else {
    snprintf(s.before, sizeof s.before, "Message in");
    snprintf(s.name, sizeof s.name, "%s", place);
    snprintf(s.after, sizeof s.after, ". ");
  }
  if (whole) addText(s, text);
}

void spokenMessage(Spoken& s, const model::MeshModel& m, model::ThreadId t, const char* sender, const char* text, bool outgoing) {
  if (outgoing) {
    snprintf(s.before, sizeof s.before, "You said:");
  } else {
    model::Contact c;
    if (sender[0]) who(s, m, sender);
    else if (t.kind == model::ThreadKind::Direct && m.contact(t.idx, c)) who(s, m, c.name);
    snprintf(s.after, sizeof s.after, " says: ");
  }
  addText(s, text);
}

int speechCut(const char* text, int max) {
  int n = 0;
  for (int w = 0; text[n] && n < max; n++) {
    const uint8_t c = (uint8_t)text[n];
    w += isdigit(c) ? 9 : isupper(c) ? 3 : c < 0x80 && ispunct(c) && !strchr(".,;:!?'\"-", c) ? 8 : 1;
    if (n && w > 130) break;
  }
  if (!text[n]) return n;
  int cut = 0;
  for (int i = 30; i < n; i++)
    if (strchr(".!?;,", text[i]) && text[i + 1] == ' ') cut = i + 1;
  for (int i = n; i > 0 && !cut; i--)
    if (text[i] == ' ') cut = i;
  if (cut) return cut;
  while (n > 1 && ((uint8_t)text[n] & 0xC0) == 0x80) n--;   // not inside a UTF-8 character
  return n;
}

}  // namespace ui

// What to say aloud about a message: plain text a speech engine reads well.
#pragma once
#include "model/model.h"

namespace ui {

// The pieces hal::Sound::say() takes.
struct Spoken {
  char before[40] = {};
  char clip[16] = {};      // the contact's id, for a recorded name ("" if unknown)
  char name[48] = {};
  char after[model::TEXT_LEN + 80] = {};
};

// A contact's recording id: its key's first 6 bytes in hex.
void clipId(const model::Contact& c, char out[16]);

// `in` as it should be said: emoji and other symbols dropped, links as "link",
// @[Name] as the name, callsigns spelled out, runs of punctuation shortened.
// UTF-8 letters stay. At most n - 1 bytes.
void speakable(char* out, int n, const char* in);

// "Message from Fin." or "Fin, in public.", then the text if `whole`.
// `text` is the thread's last message as MeshModel::lastMessage gives it.
void spokenPreview(Spoken& s, const model::MeshModel& m, const model::Thread& t, const char* text, bool whole);

// One message read out: "Fin says: ...", "You said: ...".
void spokenMessage(Spoken& s, const model::MeshModel& m, model::ThreadId t, const char* sender, const char* text, bool outgoing);

// How many bytes of `text` to give the engine at once, at most `max`: it holds
// a short clause, so a long text goes in pieces, cut after punctuation or
// between words. Digits, symbols and capitals count for more, being read as
// words or letter by letter.
int speechCut(const char* text, int max);

}  // namespace ui

// The companion protocol over TCP, the address someone types, and who a
// channel message names.
#include <unity.h>
#include <string.h>
#include <initializer_list>
#include "app/remote/stream_framer.h"
#include "app/mention.h"

using app::StreamFramer;
void setUp() {}
void tearDown() {}

static int frames(StreamFramer& f, const uint8_t* in, int n, int step, uint8_t out[][8], int* lens) {
  int got = 0;
  for (int at = 0; at < n;) {
    bool whole;
    int k = n - at < step ? n - at : step;
    at += f.feed(in + at, k, whole);
    if (f.bad()) return -1;
    if (whole) { lens[got] = f.frameLen(); memcpy(out[got++], f.frame(), f.frameLen() < 8 ? f.frameLen() : 8); }
  }
  return got;
}

void test_wrap() {
  uint8_t out[8];
  const uint8_t f[2] = {22, 3};
  TEST_ASSERT_EQUAL_INT(5, StreamFramer::wrap(out, f, 2));
  const uint8_t want[5] = {'<', 2, 0, 22, 3};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, out, 5);
}

void test_frames_in_any_pieces() {
  const uint8_t in[] = {'>', 2, 0, 7, 8, '>', 0, 0, '>', 1, 0, '>', '>', 3, 0, 1, 2, 3};
  for (int step = 1; step <= (int)sizeof in; step++) {
    StreamFramer f;
    uint8_t out[8][8];
    int lens[8];
    TEST_ASSERT_EQUAL_INT(3, frames(f, in, sizeof in, step, out, lens));
    TEST_ASSERT_EQUAL_INT(2, lens[0]);
    TEST_ASSERT_EQUAL_UINT8(8, out[0][1]);
    TEST_ASSERT_EQUAL_INT(1, lens[1]);
    TEST_ASSERT_EQUAL_UINT8('>', out[1][0]);
    TEST_ASSERT_EQUAL_INT(3, lens[2]);
  }
}

void test_too_long_is_skipped() {
  static uint8_t in[600];
  const int big = app::cp::MAX_FRAME + 40;
  in[0] = '>'; in[1] = big & 255; in[2] = big >> 8;
  memset(in + 3, '>', big);
  uint8_t* t = in + 3 + big;
  t[0] = '>'; t[1] = 1; t[2] = 0; t[3] = 99;
  StreamFramer f;
  uint8_t out[8][8];
  int lens[8];
  TEST_ASSERT_EQUAL_INT(1, frames(f, in, 3 + big + 4, 64, out, lens));
  TEST_ASSERT_EQUAL_UINT8(99, out[0][0]);
}

void test_other_protocols_are_refused() {
  StreamFramer f;
  uint8_t out[8][8];
  int lens[8];
  TEST_ASSERT_EQUAL_INT(-1, frames(f, (const uint8_t*)"HTTP/1.1 400", 12, 12, out, lens));
  f.reset();
  TEST_ASSERT_FALSE(f.bad());
}

void test_addresses() {
  char h[32];
  uint16_t p;
  TEST_ASSERT_TRUE(app::parseHost("192.168.1.20", h, sizeof h, p));
  TEST_ASSERT_EQUAL_UINT16(5000, p);
  TEST_ASSERT_TRUE(app::parseHost("node.local:5001", h, sizeof h, p));
  TEST_ASSERT_EQUAL_STRING("node.local", h);
  TEST_ASSERT_EQUAL_UINT16(5001, p);
  for (const char* bad : {"", "192.168.1.", ".local", "a b", "http://x", "x:", "x:0", "x:99999", "x:5a"})
    TEST_ASSERT_FALSE_MESSAGE(app::parseHost(bad, h, sizeof h, p), bad);
}

void test_mentions() {
  TEST_ASSERT_TRUE(app::mentions("@[Robin] hello", "Robin"));
  TEST_ASSERT_TRUE(app::mentions("hi @robin, there", "Robin"));
  TEST_ASSERT_TRUE(app::mentions("a@b.c @Robin", "Robin"));
  TEST_ASSERT_FALSE(app::mentions("@[Robinson] hello", "Robin"));
  TEST_ASSERT_FALSE(app::mentions("@Robinson hello", "Robin"));
  TEST_ASSERT_FALSE(app::mentions("Robin is out", "Robin"));
  TEST_ASSERT_FALSE(app::mentions("@[Rob] hello", "Robin"));
  TEST_ASSERT_FALSE(app::mentions("@ @[ @[]", "Robin"));
  TEST_ASSERT_FALSE(app::mentions("@[] hi", ""));
  TEST_ASSERT_TRUE(app::mentions("@[Hilltop Weather Station] hi", "Hilltop Weather Station North"));   // cut short
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_wrap);
  RUN_TEST(test_frames_in_any_pieces);
  RUN_TEST(test_too_long_is_skipped);
  RUN_TEST(test_other_protocols_are_refused);
  RUN_TEST(test_addresses);
  RUN_TEST(test_mentions);
  return UNITY_END();
}

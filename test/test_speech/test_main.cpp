// What is said aloud about a message.
#include <unity.h>
#include <string.h>
#include "ui/speech.h"

using namespace ui;

void setUp() {}
void tearDown() {}

static void says(const char* want, const char* in) {
  char out[240];
  speakable(out, sizeof out, in);
  TEST_ASSERT_EQUAL_STRING_MESSAGE(want, out, in);
}

void test_plain() {
  says("See you at 7:30.", "See you at 7:30.");
  says("915.075 on SF9", "915.075 on SF9");
  says("don't, ok", "don\xE2\x80\x99t, ok");
  says("", "");
}

void test_symbols_are_not_read() {
  says("nice", "nice \xF0\x9F\x8E\x89\xF0\x9F\x8E\x89");
  says("", "\xF0\x9F\x91\x8D");
  says("what! really?", "what!!!! *really*???");
  says("a and b", "a & b");
  says("line one line two", "line one\nline two");
}

void test_links_and_mentions() {
  says("see link now", "see https://example.org/x?y=1&z=2 now");
  says("link", "meshcore://channel/add?name=x");
  says("Fin on my way", "@[Fin] on my way");
}

void test_callsigns() {
  says("N 0 C A L L", "N0CALL");
  says("C Q C Q de N 0 C A L L", "C Q C Q de N0CALL");
  says("2 E 0 A B C ok", "2E0ABC ok");
  says("SF9 CR5 USB3", "SF9 CR5 USB3");   // no letters after the digit
  says("n0call", "n0call");
  says("M5STACK", "M5STACK");             // five letters after it: a name
}

void test_other_letters() {
  says("caf\xC3\xA9 \xD0\x9F\xD1\x80\xD0\xB8", "caf\xC3\xA9 \xD0\x9F\xD1\x80\xD0\xB8");
  says("20 degrees", "20\xC2\xB0");
}

void test_never_overflows() {
  char in[400], out[33];
  for (int len = 0; len < 399; len += 7) {
    for (int i = 0; i < len; i++) in[i] = i % 5 == 4 ? ' ' : (char)('A' + i % 26);
    in[len] = 0;
    memset(out, 'x', sizeof out);
    out[32] = 'Z';
    speakable(out, 32, in);
    TEST_ASSERT_EQUAL_CHAR('Z', out[32]);
    TEST_ASSERT_TRUE(strlen(out) < 32);
  }
  speakable(out, 8, "\xF0\x9F\x8E");   // cut off emoji
  speakable(out, 8, "@[");
}

void test_cut_into_pieces() {
  TEST_ASSERT_EQUAL(0, speechCut("", 131));
  TEST_ASSERT_EQUAL(5, speechCut("Hello", 131));
  const char* two = "This is the first sentence of the two, a bit long. And this one is the second, which goes on for quite a while after it, as they do.";
  TEST_ASSERT_EQUAL_STRING_LEN(" as they do.", two + speechCut(two, 131), 12);
  TEST_ASSERT_EQUAL(4, speechCut("1111 2222 3333 4444", 6));
  TEST_ASSERT_LESS_THAN(20, speechCut("1111 2222 3333 4444 5555 6666", 131));
  char in[300];   // no spaces, all two-byte letters: never inside one, always forward
  for (int i = 0; i < 298; i += 2) memcpy(in + i, "\xC3\xA9", 2);
  in[298] = 0;
  const char* p = in;
  for (int n; *p; p += n) {
    n = speechCut(p, 131);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL(0, n % 2);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_plain);
  RUN_TEST(test_symbols_are_not_read);
  RUN_TEST(test_links_and_mentions);
  RUN_TEST(test_callsigns);
  RUN_TEST(test_other_letters);
  RUN_TEST(test_never_overflows);
  RUN_TEST(test_cut_into_pieces);
  return UNITY_END();
}

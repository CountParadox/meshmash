// Updates over Wi-Fi: the file that says what there is, addresses as typed,
// and what an image says it is.
#include <initializer_list>
#include <unity.h>
#include "app/update_info.h"

using namespace app;

void setUp() {}
void tearDown() {}

static const char* SUM = "000102030405060708090a0b0c0d0e0f101112131415161718191A1B1C1D1E1F";
static const char* offer(char* t, const char* board, const char* file, const char* tag, const char* size, const char* sum) {
  sprintf(t, "# an update\nboard=%s\r\nbuild=12\nvoice=espeak\nsize=%s\nsha256=%s\nfile=%s\ntag=%s\nnew-key=anything", board, size, sum, file, tag);
  return t;
}

void test_offer() {
  char t[600];
  UpdateOffer o;
  TEST_ASSERT_NULL(parseOffer(offer(t, "cardputer-original", "fw_1.2.bin", "test-9", "2900000", SUM), "cardputer-original", 3342336, true, o));
  TEST_ASSERT_EQUAL(12, o.build);
  TEST_ASSERT_EQUAL(1, o.voice);
  TEST_ASSERT_EQUAL(2900000, o.size);
  TEST_ASSERT_EQUAL_STRING("fw_1.2.bin", o.file);
  TEST_ASSERT_EQUAL_STRING("test-9", o.tag);
  TEST_ASSERT_EQUAL_HEX8(0x1F, o.sha256[31]);
  auto bad = [&](const char* text, bool needTag = true) { return parseOffer(text, "cardputer-original", 3342336, needTag, o); };
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-adv", "a.bin", "x", "2900000", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "../a.bin", "x", "2900000", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a/b.bin", "x", "2900000", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin?x", "x", "2900000", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin", "..", "2900000", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin", "", "2900000", SUM)));
  TEST_ASSERT_NULL(bad(offer(t, "cardputer-original", "a.bin", "", "2900000", SUM), false));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin", "x", "3342337", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin", "x", "0", SUM)));
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin", "x", "2900000", "00")));
  char z[65];
  strcpy(z, SUM);
  z[10] = 'g';
  TEST_ASSERT_NOT_NULL(bad(offer(t, "cardputer-original", "a.bin", "x", "2900000", z)));
  TEST_ASSERT_NOT_NULL(bad(""));
  TEST_ASSERT_NOT_NULL(bad("<html><body>404 board=cardputer-original</body></html>"));
  // cut off anywhere before the end of the file name: never taken
  offer(t, "cardputer-original", "a.bin", "x", "2900000", SUM);
  for (size_t cut = 0; cut < (size_t)(strstr(t, "tag=") - t); cut++) {
    char c[600];
    memcpy(c, t, cut);
    c[cut] = 0;
    TEST_ASSERT_NOT_NULL(bad(c));
  }
}

void test_addresses() {
  char o[96];
  auto is = [&](const char* typed, const char* want) {
    TEST_ASSERT_TRUE_MESSAGE(updateBase(typed, o, sizeof o), typed);
    TEST_ASSERT_EQUAL_STRING(want, o);
  };
  is("192.168.1.5:8000", "http://192.168.1.5:8000");
  is(" http://nas.lan/fw/ ", "http://nas.lan/fw");
  is("HTTPS://example.org/a-b_c/~me", "https://example.org/a-b_c/~me");
  for (const char* t : {"", "http://", "/x", "a b", "u@host", "host?x=1", "ftp//x y", "host#1", "-host"}) TEST_ASSERT_FALSE_MESSAGE(updateBase(t, o, sizeof o), t);
  char small[12];
  TEST_ASSERT_FALSE(updateBase("192.168.1.5", small, sizeof small));
}

void test_image() {
  uint8_t head[BuildInfo::OFFSET + sizeof(BuildInfo)] = {0xE9};
  BuildInfo in = {{'M', 'C', 'B', 'U', 'I', 'L', 'D', '1'}, "cardputer-original", 9, 1, {}}, out;
  TEST_ASSERT_FALSE(readBuildInfo(head, sizeof head, out));   // an image from before
  memcpy(head + BuildInfo::OFFSET, &in, sizeof in);
  TEST_ASSERT_TRUE(readBuildInfo(head, sizeof head, out));
  TEST_ASSERT_EQUAL(9, out.build);
  TEST_ASSERT_EQUAL(1, out.voice);
  TEST_ASSERT_FALSE(readBuildInfo(head, sizeof head - 1, out));
  head[0] = '<';
  TEST_ASSERT_FALSE(readBuildInfo(head, sizeof head, out));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_offer);
  RUN_TEST(test_addresses);
  RUN_TEST(test_image);
  return UNITY_END();
}

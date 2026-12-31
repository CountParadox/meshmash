// The original Cardputer's key matrix: every crossing is the key M5Stack's
// library says it is, and bounces make no extra presses.
#include <unity.h>
#include <string.h>
#include <vector>
#include "../../boards/cardputer/matrix_scan.h"

void setUp() {}
void tearDown() {}

// M5Cardputer's IOMatrix.cpp, as published (MIT, (c) 2025 M5Stack).
static void m5(int i, int j, int& row, int& col) {
  static const int x1[7] = {0, 2, 4, 6, 8, 10, 12}, x2[7] = {1, 3, 5, 7, 9, 11, 13};
  col = i > 3 ? x1[j] : x2[j];
  int y = i > 3 ? i - 4 : i;
  row = -y + 3;
}

void test_same_keys_as_m5stack() {
  bool seen[4][14] = {};
  for (int i = 0; i < 8; i++)
    for (int j = 0; j < 7; j++) {
      int r, c, mr, mc;
      matrix::keyAt(i, j, r, c);
      m5(i, j, mr, mc);
      TEST_ASSERT_EQUAL(mr, r);
      TEST_ASSERT_EQUAL(mc, c);
      TEST_ASSERT_FALSE(seen[r][c]);
      seen[r][c] = true;
    }
}

struct Ev { int r, c; bool down; };

void test_debounce() {
  matrix::Debounce d;
  std::vector<Ev> ev;
  uint8_t none[8] = {}, key[8] = {};
  key[2] = 1 << 5;   // line 2, input 5: row 1, column 11
  auto on = [&](int r, int c, bool down) { ev.push_back({r, c, down}); };
  d.scan(key, on);
  TEST_ASSERT_EQUAL(0, ev.size());   // one scan is not enough
  d.scan(none, on);
  d.scan(key, on);
  TEST_ASSERT_EQUAL(0, ev.size());   // still bouncing
  d.scan(key, on);
  TEST_ASSERT_EQUAL(1, ev.size());
  TEST_ASSERT_EQUAL(1, ev[0].r);
  TEST_ASSERT_EQUAL(11, ev[0].c);
  TEST_ASSERT_TRUE(ev[0].down);
  for (int i = 0; i < 20; i++) d.scan(key, on);
  TEST_ASSERT_EQUAL(1, ev.size());   // held: once
  d.scan(none, on);
  d.scan(key, on);
  d.scan(none, on);
  TEST_ASSERT_EQUAL(1, ev.size());
  d.scan(none, on);
  TEST_ASSERT_EQUAL(2, ev.size());
  TEST_ASSERT_FALSE(ev[1].down);
}

void test_adopt() {   // held through an unlock: nothing until it is let go and pressed again
  matrix::Debounce d;
  int n = 0;
  uint8_t none[8] = {}, key[8] = {};
  key[0] = 1;
  auto on = [&](int, int, bool down) { n += down; };
  d.adopt(key);
  for (int i = 0; i < 5; i++) d.scan(key, on);
  TEST_ASSERT_EQUAL(0, n);
  for (int i = 0; i < 3; i++) d.scan(none, on);
  for (int i = 0; i < 3; i++) d.scan(key, on);
  TEST_ASSERT_EQUAL(1, n);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_same_keys_as_m5stack);
  RUN_TEST(test_debounce);
  RUN_TEST(test_adopt);
  return UNITY_END();
}

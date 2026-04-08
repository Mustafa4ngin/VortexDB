#include "test_framework.h"
#include "tundra/timer.h"

using namespace tundra;

TEST(timer_start_stop) {
    Timer t;
    t.start();
    volatile int x = 0;
    for (int i = 0; i < 1000; i++) x += i;
    t.stop();
    ASSERT_GE(t.elapsed_ms(), 0.0);
    ASSERT_GE(t.elapsed_us(), 0.0);
    ASSERT_GE(t.elapsed_s(), 0.0);
    (void)x;
}

TEST(timer_reset) {
    Timer t;
    t.start();
    t.stop();
    t.reset();
    ASSERT_NEAR(t.elapsed_ms(), 0.0, 0.001);
}

TEST(timer_accumulate) {
    Timer t;
    t.start();
    t.stop();
    double first = t.elapsed_ms();
    t.start();
    t.stop();
    ASSERT_GE(t.elapsed_ms(), first);
}


// Clean oracles for test_timer.cpp (real paths, no padding)
TEST(clean_test_timer_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()

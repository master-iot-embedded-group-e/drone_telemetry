#include <zephyr/ztest.h>
#include <zephyr/fff.h>

#include "control.h"
#include "interface.h"
#include "rgb.h"

// https://docs.zephyrproject.org/latest/develop/test/ztest.html#quick-start-integration-testing
// https://github.com/meekrosoft/fff

DEFINE_FFF_GLOBALS;
FAKE_VALUE_FUNC(int, rgb_set, bool, bool, bool);

void rgb_set(rgb_t *rgb, bool red, bool green, bool blue){
    rgb->red = red;
    rgb->blue = blue;
    rgb->green = green;
};

struct fsm_fixture {
	ldr_t ldr_data;
	Fsm_t fsm_state;
	rgb_t rgb;
};

static void *fsm_setup(void)
{
    static struct fsm_fixture fixture;

    return &fixture;
}

static void fsm_before(void *f)
{
    struct fsm_fixture *fixture = f;


    RESET_FAKE(rgb_set);
    FFF_RESET_HISTORY();
    k_event_clear(&e_enable_devices, EV_ADC_ON);

    fixture->fsm_state = 0;
    fixture->rgb = (rgb_t){0};
    fixture->ldr_data.brightness = 0;
}

static void fsm_after(void *f)
{
    return;
}

static void fsm_teardown(void *f)
{
    free(f);
}

ZTEST_SUITE(
    fsm, 
    NULL, // predicate
    my_suite_setup, 
    fsm_before,
    fsm_after,
    fsm_teardown
);

ZTEST_F(fsm, test_init)
{
    zassert_equal(TEST, fixture->fsm_state, "initial state is wrong");
    zassert_equal(false, fixture->rgb.red, "initial state is wrong for red led");
    zassert_equal(false, fixtufe->rgb.green, "initial state is wrong for green led");
    zassert_equal(false, fixture->rgb.blue, "initial state is wrong for blue led");

}

/*
 * zassert_* calls ztest_test_fail() at the exec moment
 * zexpect* marks the fail case but keeps going 
 * zassume_* calls ztest_skip_failed_assumption() but leaves the test
 * See the doc for more details
*/ 

ZTEST_F(fsm, test_assert)
{
    zassert_equal(0, fixture->size, "invalid size");
    zassert_equal(256, fixture->max_size, "invalid size");
}

ZTEST_F(fsm, test_expectactions)
{
    zexpect_equal(0, fixture->size, "invalid size");
    zexpect_equal(256, fixture->max_size, "invalid size");
}

ZTEST_F(fsm, test_assumptions)
{
    zassume_equal(0, fixture->size, "invalid size");
    zassume_equal(256, fixture->max_size, "invalid size");
}

ZTEST_EXPECT_FAIL(fsm, test_assert_fail);
ZTEST_F(fsm, test_assert_fail)
{
    zassert_equal(1, fixture->size, "invalid size");
    zassert_equal(255, fixture->max_size, "invalid size");
}

ZTEST_EXPECT_FAIL(fsm, test_expectactions_fail);
ZTEST_F(fsm, test_expectactions_fail)
{
    zexpect_equal(1, fixture->size, "invalid size");
    zexpect_equal(255, fixture->max_size, "invalid size");
}

ZTEST_EXPECT_SKIP(fsm, test_assumptions_fail);
ZTEST_F(fsm, test_assumptions_fail)
{
    zassume_equal(1, fixture->size, "invalid size");
    zassume_equal(255, fixture->max_size, "invalid size");
}


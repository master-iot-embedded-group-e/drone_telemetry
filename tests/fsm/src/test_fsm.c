#include <zephyr/ztest.h>
#include <zephyr/fff.h>

#include "control.h"
#include "interface.h"
#include "rgb.h"

// https://docs.zephyrproject.org/latest/develop/test/ztest.html#quick-start-integration-testing
// https://github.com/meekrosoft/fff

DEFINE_FFF_GLOBALS;
FAKE_VALUE_FUNC(int, rgb_set,  bool, bool, bool);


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
    return;
}

ZTEST_SUITE(
    fsm, 
    NULL, // predicate
    fsm_setup, 
    fsm_before,
    fsm_after,
    fsm_teardown
);

ZTEST_F(fsm, test_init)
{
    fsm(&fixture->fsm_state, &fixture->ldr_data, &fixture->rgb);
    zassert_equal(TEST, fixture->fsm_state, "initial state is wrong");
    zassert_equal(false, fixture->rgb.red, "initial state is wrong for red led");
    zassert_equal(false, fixture->rgb.green, "initial state is wrong for green led");
    zassert_equal(false, fixture->rgb.blue, "initial state is wrong for blue led");

}

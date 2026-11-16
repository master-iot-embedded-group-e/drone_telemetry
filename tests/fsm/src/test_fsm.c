#include <zephyr/ztest.h>
#include <zephyr/fff.h>

#include "control.h"
#include "interface.h"
#include "rgb.h"
#include "test_mode_report.h"

// https://docs.zephyrproject.org/latest/develop/test/ztest.html#quick-start-integration-testing
// https://github.com/meekrosoft/fff

DEFINE_FFF_GLOBALS;
FAKE_VALUE_FUNC(int, rgb_set_color, rgb_t);
FAKE_VOID_FUNC(gps_snapshot_get, struct gps_snapshot *);
FAKE_VOID_FUNC(imu_snapshot_get, struct imu_snapshot *);
FAKE_VOID_FUNC(ldr_snapshot_get, struct ldr_snapshot *);
FAKE_VOID_FUNC(temp_hum_snapshot_get, struct temp_hum_snapshot *);
FAKE_VALUE_FUNC(size_t, test_report_format, char *, size_t, const struct gps_snapshot *,
                const struct imu_snapshot *, const struct ldr_snapshot *,
                const struct temp_hum_snapshot *);


struct fsm_fixture {
	uint8_t brightness;
	Fsm_t fsm_state;
};

typedef enum {
    FSM_EV_BUTTON = 1,
    FSM_EV_LDR = 2
} FSM_event_t;

static void press_b1(struct fsm_fixture *fixture)
{
    fsm(&fixture->fsm_state, fixture->brightness, FSM_EV_BUTTON);
}

//static void new_ldr_sample(struct fsm_fixture *fixture, uint8_t brightness)
//{
//        fixture->brightness = brightness;
//        fsm(&fixture->fsm_state, fixture->brightness, FSM_EV_LDR);
//}

static void *fsm_setup(void)
{
    static struct fsm_fixture fixture;

    return &fixture;
}

static void fsm_before(void *f)
{
    struct fsm_fixture *fixture = f;


    RESET_FAKE(rgb_set_color);
    RESET_FAKE(gps_snapshot_get);
    RESET_FAKE(imu_snapshot_get);
    RESET_FAKE(ldr_snapshot_get);
    RESET_FAKE(temp_hum_snapshot_get);
    RESET_FAKE(test_report_format);
    FFF_RESET_HISTORY();
    k_event_clear(&e_enable_devices, EV_ADC_ON);

    fixture->fsm_state = FSM_INITIAL_STATE;
    fixture->brightness = 0;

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

// The system starts in test mode
ZTEST_F(fsm, test_init)
{
    for (int i= 0; i<10 ; i++) {
        fsm(&fixture->fsm_state, fixture->brightness, 0);
        zassert_equal(TEST, FSM_INITIAL_STATE, "initial state is wrong");
        zassert_equal(TEST, fixture->fsm_state, "initial state is wrong");
        zassert_equal(false, rgb_set_color_fake.arg0_val.red, "initial state is wrong for red led");
        zassert_equal(false, rgb_set_color_fake.arg0_val.green, "initial state is wrong for green led");
        zassert_equal(true, rgb_set_color_fake.arg0_val.blue, "initial state is wrong for blue led");
    }
}

ZTEST_F(fsm, test_test_to_normal)
{
    fixture->fsm_state = TEST;
    press_b1(fixture);
    zassert_equal(NORMAL, fixture->fsm_state, "should have gone to NORMAL state from TEST. %d -> %d",TEST, fixture->fsm_state);
}

ZTEST_F(fsm, test_normal_to_simu)
{
    fixture->fsm_state = NORMAL;
    press_b1(fixture);
    zassert_equal(SIMU, fixture->fsm_state, "should have gone to SIMU state from NORMAL. %d -> %d", NORMAL, fixture->fsm_state);
}

ZTEST_F(fsm, test_simu_to_test)
{
    fixture->fsm_state = SIMU;
    press_b1(fixture);
    zassert_equal(TEST, fixture->fsm_state, "should have gone to TEST state from SIMU. %d -> %d",SIMU, fixture->fsm_state);
}

// Circular mode changes from button
ZTEST_F(fsm, test_circular_mode)
{
    const Fsm_t modes[] = {TEST, NORMAL, SIMU};
    const size_t cycles = 3;

    zassert_equal(TEST, fixture->fsm_state, "must start in TEST, got %d", fixture->fsm_state);

    for (size_t press = 1; press <= cycles * ARRAY_SIZE(modes); press++) {
        Fsm_t expected = modes[press % ARRAY_SIZE(modes)];

        press_b1(fixture);
        zassert_equal(expected, fixture->fsm_state,
                      "press %zu: expected %d, got %d", press, expected, fixture->fsm_state);
    }
}


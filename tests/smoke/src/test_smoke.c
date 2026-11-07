#include <stdlib.h>
#include <zephyr/ztest.h>

// https://docs.zephyrproject.org/latest/develop/test/ztest.html#quick-start-integration-testing
//
struct smoke_fixture {
    size_t max_size;
    size_t size;
    uint8_t buff[1];
};

static void *my_suite_setup(void)
{
    struct smoke_fixture *fixture = malloc(sizeof(struct smoke_fixture) + 255);
    zassume_not_null(fixture, NULL);
    fixture->max_size = 256;

    return fixture;
}

static void smoke_before(void *f)
{
    struct smoke_fixture *fixture = (struct smoke_fixture *)f;
    memset(fixture->buff, 0, fixture->max_size);
    fixture->size = 0;
}

static void smoke_after(void *f)
{
    return;
}

static void smoke_teardown(void *f)
{
    free(f);
}

ZTEST_SUITE(
    smoke, 
    NULL, // predicate
    my_suite_setup, 
    smoke_before,
    smoke_after,
    smoke_teardown
);

/*
 * zassert_* calls ztest_test_fail() at the exec moment
 * zexpect* marks the fail case but keeps going 
 * zassume_* calls ztest_skip_failed_assumption() but leaves the test
 * See the doc for more details
*/ 

ZTEST_F(smoke, test_assert)
{
    zassert_equal(0, fixture->size, "invalid size");
    zassert_equal(256, fixture->max_size, "invalid size");
}

ZTEST_F(smoke, test_expectactions)
{
    zexpect_equal(0, fixture->size, "invalid size");
    zexpect_equal(256, fixture->max_size, "invalid size");
}

ZTEST_F(smoke, test_assumptions)
{
    zassume_equal(0, fixture->size, "invalid size");
    zassume_equal(256, fixture->max_size, "invalid size");
}

ZTEST_EXPECT_FAIL(smoke, test_assert_fail);
ZTEST_F(smoke, test_assert_fail)
{
    zassert_equal(1, fixture->size, "invalid size");
    zassert_equal(255, fixture->max_size, "invalid size");
}

ZTEST_EXPECT_FAIL(smoke, test_expectactions_fail);
ZTEST_F(smoke, test_expectactions_fail)
{
    zexpect_equal(1, fixture->size, "invalid size");
    zexpect_equal(255, fixture->max_size, "invalid size");
}

ZTEST_EXPECT_SKIP(smoke, test_assumptions_fail);
ZTEST_F(smoke, test_assumptions_fail)
{
    zassume_equal(1, fixture->size, "invalid size");
    zassume_equal(255, fixture->max_size, "invalid size");
}


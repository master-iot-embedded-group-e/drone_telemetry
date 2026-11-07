#include <stdlib.h>
#include <zephyr/ztest.h>

// https://docs.zephyrproject.org/latest/develop/test/ztest.html#quick-start-integration-testing
//
struct my_suite_fixture {
    size_t max_size;
    size_t size;
    uint8_t buff[1];
};

static void *my_suite_setup(void)
{
    struct my_suite_fixture *fixture = malloc(sizeof(struct my_suite_fixture) + 255);
    zassume_not_null(fixture, NULL);
    fixture->max_size = 256;

    return fixture;
}

static void smoke_before(void *f)
{
    struct my_suite_fixture *fixture = (struct my_suite_fixture *)f;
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

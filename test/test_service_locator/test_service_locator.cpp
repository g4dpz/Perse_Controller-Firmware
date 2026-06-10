#include <unity.h>
#include "Util/Services.h"

void setUp(void) {}
void tearDown(void) {}

// --- Set/Get round-trip tests ---

void test_set_then_get_returns_pointer(void) {
    ServiceLocator locator;
    int dummy = 42;

    locator.set(Service::Battery, &dummy);
    TEST_ASSERT_EQUAL_PTR(&dummy, locator.get(Service::Battery));
}

void test_set_multiple_services(void) {
    ServiceLocator locator;
    int a = 1, b = 2, c = 3;

    locator.set(Service::WiFi, &a);
    locator.set(Service::TCP, &b);
    locator.set(Service::Comm, &c);

    TEST_ASSERT_EQUAL_PTR(&a, locator.get(Service::WiFi));
    TEST_ASSERT_EQUAL_PTR(&b, locator.get(Service::TCP));
    TEST_ASSERT_EQUAL_PTR(&c, locator.get(Service::Comm));
}

// --- Unregistered service returns nullptr ---

void test_get_unregistered_returns_nullptr(void) {
    ServiceLocator locator;

    TEST_ASSERT_NULL(locator.get(Service::Input));
    TEST_ASSERT_NULL(locator.get(Service::LED));
}

// --- Overwrite tests ---

void test_overwrite_replaces_pointer(void) {
    ServiceLocator locator;
    int first = 10;
    int second = 20;

    locator.set(Service::Battery, &first);
    TEST_ASSERT_EQUAL_PTR(&first, locator.get(Service::Battery));

    locator.set(Service::Battery, &second);
    TEST_ASSERT_EQUAL_PTR(&second, locator.get(Service::Battery));
}

void test_overwrite_does_not_affect_other_services(void) {
    ServiceLocator locator;
    int a = 1, b = 2, c = 3;

    locator.set(Service::WiFi, &a);
    locator.set(Service::TCP, &b);

    // Overwrite WiFi
    locator.set(Service::WiFi, &c);

    // TCP should be unchanged
    TEST_ASSERT_EQUAL_PTR(&b, locator.get(Service::TCP));
    TEST_ASSERT_EQUAL_PTR(&c, locator.get(Service::WiFi));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();

    RUN_TEST(test_set_then_get_returns_pointer);
    RUN_TEST(test_set_multiple_services);
    RUN_TEST(test_get_unregistered_returns_nullptr);
    RUN_TEST(test_overwrite_replaces_pointer);
    RUN_TEST(test_overwrite_does_not_affect_other_services);

    return UNITY_END();
}

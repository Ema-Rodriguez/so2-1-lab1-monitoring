#include "unity.h"
extern void test_initialize_supplies(void);
extern void test_update_supplies(void);
extern void test_supplies_json_roundtrip(void);

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_initialize_supplies);
    RUN_TEST(test_update_supplies);
    RUN_TEST(test_supplies_json_roundtrip);
    return UNITY_END();
}

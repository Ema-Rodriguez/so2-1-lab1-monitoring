#include "unity.h"
#include "supplies_data_module.h"
#include <string.h>
#include <stdlib.h>

void setUp(void) {}
void tearDown(void) {}

void test_initialize_supplies(void) {
    Supplies supplies;
    initialize_supplies(&supplies);
    
    TEST_ASSERT_EQUAL(100, supplies.food.meat);
    TEST_ASSERT_EQUAL(200, supplies.food.vegetables);
    TEST_ASSERT_EQUAL(50, supplies.medicine.antibiotics);
}

void test_update_supplies(void) {
    Supplies supplies;
    initialize_supplies(&supplies);
    
    update_supplies(&supplies, 0, 0, 500); // Food, meat, 500
    TEST_ASSERT_EQUAL(500, supplies.food.meat);
    
    update_supplies(&supplies, 1, 1, 300); // Medicine, analgesics, 300
    TEST_ASSERT_EQUAL(300, supplies.medicine.analgesics);
}

void test_supplies_json_roundtrip(void) {
    Supplies original, parsed;
    initialize_supplies(&original);
    update_supplies(&original, 0, 3, 9999);
    
    char *json_str = supplies_to_json(&original);
    TEST_ASSERT_NOT_NULL(json_str);
    
    // Initialize parsed to zeros
    memset(&parsed, 0, sizeof(Supplies));
    
    supplies_from_json(&parsed, json_str);
    
    TEST_ASSERT_EQUAL(original.food.meat, parsed.food.meat);
    TEST_ASSERT_EQUAL(original.food.water, parsed.food.water);
    TEST_ASSERT_EQUAL(original.medicine.bandages, parsed.medicine.bandages);
    
    free(json_str);
}

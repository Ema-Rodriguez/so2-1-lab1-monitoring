#ifndef SUPPLIES_DATA_MODULE_H
#define SUPPLIES_DATA_MODULE_H

typedef struct {
    int meat;
    int vegetables;
    int fruits;
    int water;
} FoodSupplies;

typedef struct {
    int antibiotics;
    int analgesics;
    int bandages;
} MedicineSupplies;

typedef struct {
    FoodSupplies food;
    MedicineSupplies medicine;
} Supplies;

void initialize_supplies(Supplies *supplies);
void update_supplies(Supplies *supplies, int group, int type, int value);
char *supplies_to_json(const Supplies *supplies);
void supplies_from_json(Supplies *supplies, const char *json_str);

#endif

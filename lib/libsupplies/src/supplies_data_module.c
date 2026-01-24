#include "supplies_data_module.h"
#include <cjson/cJSON.h>
#include <stdlib.h>
#include <string.h>

void initialize_supplies(Supplies *supplies) {
    supplies->food.meat = 100;
    supplies->food.vegetables = 200;
    supplies->food.fruits = 150;
    supplies->food.water = 1000;
    
    supplies->medicine.antibiotics = 50;
    supplies->medicine.analgesics = 100;
    supplies->medicine.bandages = 100;
}

void update_supplies(Supplies *supplies, int group, int type, int value) {
    if (group == 0) { // Food
        if (type == 0) supplies->food.meat = value;
        else if (type == 1) supplies->food.vegetables = value;
        else if (type == 2) supplies->food.fruits = value;
        else if (type == 3) supplies->food.water = value;
    } else if (group == 1) { // Medicine
        if (type == 0) supplies->medicine.antibiotics = value;
        else if (type == 1) supplies->medicine.analgesics = value;
        else if (type == 2) supplies->medicine.bandages = value;
    }
}

char *supplies_to_json(const Supplies *supplies) {
    cJSON *root = cJSON_CreateObject();
    cJSON *food = cJSON_CreateObject();
    cJSON *medicine = cJSON_CreateObject();

    cJSON_AddItemToObject(root, "food", food);
    cJSON_AddNumberToObject(food, "meat", supplies->food.meat);
    cJSON_AddNumberToObject(food, "vegetables", supplies->food.vegetables);
    cJSON_AddNumberToObject(food, "fruits", supplies->food.fruits);
    cJSON_AddNumberToObject(food, "water", supplies->food.water);

    cJSON_AddItemToObject(root, "medicine", medicine);
    cJSON_AddNumberToObject(medicine, "antibiotics", supplies->medicine.antibiotics);
    cJSON_AddNumberToObject(medicine, "analgesics", supplies->medicine.analgesics);
    cJSON_AddNumberToObject(medicine, "bandages", supplies->medicine.bandages);

    char *string = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return string;
}

void supplies_from_json(Supplies *supplies, const char *json_str) {
    cJSON *root = cJSON_Parse(json_str);
    if (root == NULL) return;
    
    cJSON *food = cJSON_GetObjectItem(root, "food");
    cJSON *medicine = cJSON_GetObjectItem(root, "medicine");

    if (food != NULL) {
        cJSON *meat = cJSON_GetObjectItem(food, "meat");
        if (meat) supplies->food.meat = meat->valueint;
        
        cJSON *veg = cJSON_GetObjectItem(food, "vegetables");
        if (veg) supplies->food.vegetables = veg->valueint;
        
        cJSON *fruits = cJSON_GetObjectItem(food, "fruits");
        if (fruits) supplies->food.fruits = fruits->valueint;
        
        cJSON *water = cJSON_GetObjectItem(food, "water");
        if (water) supplies->food.water = water->valueint;
    }

    if (medicine != NULL) {
        cJSON *antibiotics = cJSON_GetObjectItem(medicine, "antibiotics");
        if (antibiotics) supplies->medicine.antibiotics = antibiotics->valueint;
        
        cJSON *analgesics = cJSON_GetObjectItem(medicine, "analgesics");
        if (analgesics) supplies->medicine.analgesics = analgesics->valueint;
        
        cJSON *bandages = cJSON_GetObjectItem(medicine, "bandages");
        if (bandages) supplies->medicine.bandages = bandages->valueint;
    }

    cJSON_Delete(root);
}

add_library(libsupplies STATIC src/supplies_data_module.c)
target_include_directories(libsupplies PUBLIC include ${cJSON_SOURCE_DIR})
target_link_libraries(libsupplies PUBLIC cjson)

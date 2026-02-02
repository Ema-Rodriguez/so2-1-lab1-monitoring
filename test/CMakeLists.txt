add_executable(test_suite test_runner.c test_supplies.c)
target_include_directories(test_suite PRIVATE ${CMAKE_SOURCE_DIR}/lib/libsupplies/include ${CMAKE_SOURCE_DIR}/lib/libalerts/include ${CMAKE_SOURCE_DIR}/lib/libemergency/include ${cJSON_SOURCE_DIR})
target_link_libraries(test_suite PRIVATE unity libsupplies cjson)
add_test(NAME AllTests COMMAND test_suite)

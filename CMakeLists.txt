cmake_minimum_required(VERSION 3.25 FATAL_ERROR)

project(
    "MonitoringApp"
    VERSION 1.0.0
    DESCRIPTION "Server-Client monitoring application for The Last of Us"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g -Wall -Wextra -Wpedantic -Werror")

# Coverage Support
option(RUN_COVERAGE "Enable coverage reporting" OFF)
if(RUN_COVERAGE)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} --coverage -fprofile-arcs -ftest-coverage")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} --coverage")
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} --coverage")
endif()

# FetchContent for external dependencies
include(FetchContent)

# 1. cJSON
set(cJSON_GET_URL "https://github.com/DaveGamble/cJSON.git")
option(ENABLE_CJSON_TEST "Enable cJSON tests" OFF)
FetchContent_Declare(
    cJSON
    GIT_REPOSITORY ${cJSON_GET_URL}
    GIT_TAG v1.7.18
)
FetchContent_MakeAvailable(cJSON)

# 2. Unity for Testing
FetchContent_Declare(
    unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG v2.5.2
)
FetchContent_MakeAvailable(unity)

# Include directories
include_directories(include ${cJSON_SOURCE_DIR})

# Subdirectories for libraries
add_subdirectory(lib/libalerts)
add_subdirectory(lib/libsupplies)
add_subdirectory(lib/libemergency)

# Executables
file(GLOB SERVER_SOURCES "src/server/*.c")
file(GLOB CLIENT_SOURCES "src/client/*.c")

add_executable(Server ${SERVER_SOURCES})
add_executable(Client ${CLIENT_SOURCES})

# Target Includes
target_include_directories(Server PUBLIC lib/libemergency/include lib/libalerts/include lib/libsupplies/include ${cJSON_SOURCE_DIR})
target_include_directories(Client PUBLIC include ${cJSON_SOURCE_DIR})

find_package(Threads REQUIRED)

# Link libraries (rt is required for POSIX Message Queues)
target_link_libraries(Server libalerts libsupplies libemergency cjson rt Threads::Threads)
target_link_libraries(Client cjson rt Threads::Threads)

# CPack configuration for DEB and RPM
set(CPACK_PACKAGE_NAME "MonitoringApp")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_PACKAGE_CONTACT "Emanuel Rodriguez <emanuel.rodriguez@mi.unc.edu.ar>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Monitoring Application - Lab1")
set(CPACK_GENERATOR "DEB;RPM")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
set(CPACK_RPM_PACKAGE_ARCHITECTURE "x86_64")

install(TARGETS Server Client DESTINATION bin)
install(TARGETS libemergency DESTINATION lib)

include(CPack)

# Tests
enable_testing()
add_subdirectory(test)

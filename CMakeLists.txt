cmake_minimum_required(VERSION 3.25)
project(ruz-spbstu-tracker LANGUAGES CXX VERSION 0.1)

option(RUZ_TRACKER_BUILD_TESTS  "Enable building tests"  ON)
option(RUZ_TRACKER_BUILD_SERVER "Enable building server" ON)
option(RUZ_TRACKER_BUILD_CLIENT "Enable building client" ON)

include(cmake/dependencies.cmake)
include(cmake/project_options.cmake)

add_subdirectory(src/common)

if(RUZ_TRACKER_BUILD_SERVER)
    add_subdirectory(src/server)
endif()

if(RUZ_TRACKER_BUILD_CLIENT)
    add_subdirectory(src/client)
endif()

if(RUZ_TRACKER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

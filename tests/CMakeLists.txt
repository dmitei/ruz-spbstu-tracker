include(GoogleTest)

function(add_gtest TARGET SRC)
    add_executable(${TARGET} ${SRC})
    target_link_libraries(${TARGET} PRIVATE
	project_options
	common_lib
        server_lib
        client_lib
        GTest::gtest_main
    )
    gtest_discover_tests(${TARGET})
endfunction()

set(TEST_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/test_auth_api.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/test_tracker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/test_keep.cpp
)

foreach(TEST_FILE ${TEST_SOURCES})
    get_filename_component(TEST_NAME ${TEST_FILE} NAME_WE)
    add_gtest(${TEST_NAME} ${TEST_FILE})
endforeach()


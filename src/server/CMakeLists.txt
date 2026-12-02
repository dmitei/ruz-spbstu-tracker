find_package(PostgreSQL REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)

add_library(server_lib STATIC
    auth_api.cpp
    ruz_client.cpp
    tracker.cpp
    tracker_api.cpp
)

target_link_libraries(server_lib PUBLIC
    project_options
    common_lib
    httplib::httplib
    nlohmann_json::nlohmann_json
    PRIVATE OpenSSL::Crypto PostgreSQL::PostgreSQL
)

target_compile_features(server_lib PUBLIC
    cxx_std_20
)

target_include_directories(server_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

add_executable(server
    main.cpp
)

target_link_libraries(server PRIVATE
    server_lib
)

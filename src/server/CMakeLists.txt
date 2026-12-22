add_library(server_lib STATIC
    application.cpp
    catalogue.cpp
    config.cpp
    demo_changes.cpp
    database.cpp
    routes.cpp
    ruz_client.cpp
)

target_link_libraries(server_lib PUBLIC
    project_options
    common_lib
    httplib::httplib
    nlohmann_json::nlohmann_json
    pqxx
)

target_compile_features(server_lib PUBLIC
    cxx_std_20
)

target_include_directories(server_lib PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
)

add_executable(server
    main.cpp
)

target_link_libraries(server PRIVATE
    server_lib
)

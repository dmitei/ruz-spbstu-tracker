add_library(client_lib STATIC
    config/client_config.cpp
    storage/file_token_storage.cpp
    network/http_api_client.cpp
    network/async_api_client.cpp
    app/client_controller.cpp
    ui/tui_view.cpp
)

target_link_libraries(client_lib PUBLIC
    project_options
    common_lib
    httplib::httplib
    nlohmann_json::nlohmann_json
    ftxui::screen
    ftxui::dom
    ftxui::component
)

target_compile_features(client_lib PUBLIC
    cxx_std_20
)

target_include_directories(client_lib PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
)

add_executable(client
    main.cpp
)

target_link_libraries(client PRIVATE
    client_lib
)

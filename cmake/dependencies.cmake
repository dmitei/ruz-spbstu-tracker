include(FetchContent)

option(RUZ_TRACKER_FETCH_DEPS "Use FetchContent instead of find_package" ON)

function(add_dependency target_name pkg_name url tag)
    if(RUZ_TRACKER_FETCH_DEPS)
        find_package(${pkg_name} QUIET)
        if(NOT ${pkg_name}_FOUND)
            FetchContent_Declare(${target_name} GIT_REPOSITORY ${url} GIT_TAG ${tag})
            FetchContent_MakeAvailable(${target_name})
        endif()
    else()
        find_package(${pkg_name} REQUIRED)
    endif()
endfunction()

if(MSVC)
    set(HTTPLIB_USE_ZLIB_IF_AVAILABLE FALSE CACHE BOOL "" FORCE)
    set(HTTPLIB_USE_BROTLI_IF_AVAILABLE FALSE CACHE BOOL "" FORCE)
endif()

if(RUZ_TRACKER_BUILD_SERVER)
    set(HTTPLIB_REQUIRE_OPENSSL ON CACHE BOOL "" FORCE)
else()
    set(HTTPLIB_REQUIRE_OPENSSL OFF CACHE BOOL "" FORCE)
endif()

add_dependency(
    nlohmann_json
    nlohmann_json
    https://github.com/nlohmann/json.git
    v3.12.0
)

add_dependency(
    cpp-httplib
    httplib
    https://github.com/yhirose/cpp-httplib.git
    v0.65.0
)

if(RUZ_TRACKER_BUILD_CLIENT)
    add_dependency(
        ftxui
        ftxui
        https://github.com/ArthurSonzogni/FTXUI.git
        v7.0.0
    )
endif()

if(RUZ_TRACKER_BUILD_SERVER)
    add_dependency(
        libpqxx
        libpqxx
        https://github.com/jtv/libpqxx.git
        8.0.2
    )
endif()

if(RUZ_TRACKER_BUILD_TESTS)
    add_dependency(
        googletest
        GTest
        https://github.com/google/googletest.git
        v1.18.0
    )
endif()

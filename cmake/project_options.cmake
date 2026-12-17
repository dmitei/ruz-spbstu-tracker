add_library(project_options INTERFACE)

target_compile_features(project_options INTERFACE cxx_std_20)

option(RUZ_TRACKER_ENABLE_SAN "Enable sanitizers on Linux" OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(project_options INTERFACE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall>
        $<$<COMPILE_LANGUAGE:CXX>:-Wextra>
        $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>
    )
elseif(MSVC)
    target_compile_options(project_options INTERFACE
        $<$<COMPILE_LANGUAGE:CXX>:/W4>
        $<$<COMPILE_LANGUAGE:CXX>:/permissive->
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
    )
endif()

if(RUZ_TRACKER_ENABLE_SAN AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set(_san_flags -fsanitize=address,undefined,leak -fno-omit-frame-pointer)
    target_compile_options(project_options INTERFACE ${_san_flags})
    target_link_options(project_options INTERFACE ${_san_flags})
endif()

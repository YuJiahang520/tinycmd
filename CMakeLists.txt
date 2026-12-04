cmake_minimum_required(VERSION 3.10)

# Pure C99 library, keeps cross-toolchain detection simple.
project(tinycmd LANGUAGES C)

option(TINYCMD_BUILD_TESTS "Build tinycmd unit test suite" ON)
option(TINYCMD_BUILD_EXAMPLES "Build tinycmd host examples" ON)

add_library(tinycmd STATIC
    src/tinycmd.c
    src/tinycmd_dispatch.c
)

target_include_directories(tinycmd PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

set_target_properties(tinycmd PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(tinycmd PRIVATE /W4)
else()
    target_compile_options(tinycmd PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

if(TINYCMD_BUILD_TESTS)
    include(CTest)

    add_executable(test_tinycmd
        main.c
        tests/test_tinycmd.c
        tests/test_dispatch_extra.c
    )
    target_link_libraries(test_tinycmd PRIVATE tinycmd)
    set_target_properties(test_tinycmd PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(MSVC)
        target_compile_options(test_tinycmd PRIVATE /W4)
    else()
        target_compile_options(test_tinycmd PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME tinycmd_unit_tests COMMAND test_tinycmd)
endif()

if(TINYCMD_BUILD_EXAMPLES)
    add_executable(pc_terminal examples/pc_terminal.c)
    target_link_libraries(pc_terminal PRIVATE tinycmd)
    set_target_properties(pc_terminal PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(MSVC)
        target_compile_options(pc_terminal PRIVATE /W4)
    else()
        target_compile_options(pc_terminal PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

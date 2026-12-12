cmake_minimum_required(VERSION 3.24)
project(xp_update_helper_smoke LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32)
    message(FATAL_ERROR "This smoke test exercises real Windows process/file locks")
endif()
add_executable(update_helper_smoke
    parent.cpp
    ../../src/update/fork_helper.cpp
    ../../src/update/fork_install.cpp
    ../../src/update/sha256.cpp)
target_include_directories(update_helper_smoke PRIVATE ../../src)
target_link_libraries(update_helper_smoke PRIVATE user32)
if(MSVC)
    target_compile_options(update_helper_smoke PRIVATE /utf-8 /W4)
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
enable_testing()
add_test(NAME post_exit_update
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/smoke.py" "$<TARGET_FILE:update_helper_smoke>")
set_tests_properties(post_exit_update PROPERTIES TIMEOUT 90)

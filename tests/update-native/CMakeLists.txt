cmake_minimum_required(VERSION 3.24)
project(xp_update_native_tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

# Same embedded catalogs as the application, without SDL or cross dependencies.
set(catalog_sources "")
foreach(pair "fr;fr" "de;de" "es;es" "it;it" "ja;ja" "zh_cn;zh-CN" "ru;ru")
    list(GET pair 0 symbol)
    list(GET pair 1 code)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/lang_${symbol}.cpp")
    add_custom_command(OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${ROOT}/assets/lang/${code}.po"
            "-DOUTPUT=${output}" "-DSYMBOL=metrozero_lang_${symbol}" -P "${ROOT}/cmake/embed.cmake"
        DEPENDS "${ROOT}/assets/lang/${code}.po" "${ROOT}/cmake/embed.cmake")
    list(APPEND catalog_sources "${output}")
endforeach()
add_library(native_i18n STATIC "${ROOT}/src/app/i18n.cpp" ${catalog_sources})
target_include_directories(native_i18n PUBLIC "${ROOT}/src")
add_executable(update_test "${ROOT}/tests/update_test.cpp"
    "${ROOT}/src/update/update_core.cpp" "${ROOT}/src/update/sha256.cpp"
    "${ROOT}/src/update/fork_install.cpp" "${ROOT}/src/update/fork_helper.cpp")
target_link_libraries(update_test PRIVATE native_i18n)
target_compile_definitions(update_test PRIVATE METROZERO_HAVE_ZLIB=0 METROZERO_TEST_DATA="${ROOT}/tests/data")
add_executable(i18n_test "${ROOT}/tests/i18n_test.cpp")
target_link_libraries(i18n_test PRIVATE native_i18n)
target_compile_definitions(i18n_test PRIVATE METROZERO_LANG_DIR="${ROOT}/assets/lang")
if(NOT MSVC)
    target_compile_options(update_test PRIVATE -Wall -Wextra -Werror)
    target_compile_options(native_i18n PRIVATE -Wall -Wextra -Werror)
endif()
enable_testing()
add_test(NAME fork_updates COMMAND update_test)
add_test(NAME translations COMMAND i18n_test)

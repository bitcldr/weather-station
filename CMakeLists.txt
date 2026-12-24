cmake_minimum_required(VERSION 3.20)
project(weather_station C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
cmake_policy(SET CMP0135 NEW)
include(FetchContent)
FetchContent_Declare(doctest URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.tar.gz)
FetchContent_Declare(cjson_src URL https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.19.tar.gz
  SOURCE_SUBDIR none)  # only two files are needed, not its own build
FetchContent_MakeAvailable(doctest cjson_src)
add_library(cjson STATIC ${cjson_src_SOURCE_DIR}/cJSON.c)
target_compile_options(cjson PRIVATE -w)
target_include_directories(cjson SYSTEM PUBLIC ${cjson_src_SOURCE_DIR})

add_subdirectory(third_party)
add_subdirectory(core)

add_subdirectory(sim)

enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(unit_tests ${TEST_SOURCES})
target_link_libraries(unit_tests PRIVATE core doctest::doctest)
if(APPLE)
  # Only the simulator needs SDL. With the address sanitizer, SDL aborts when macOS loads it.
  target_link_options(unit_tests PRIVATE -Wl,-dead_strip_dylibs)
endif()
target_compile_options(unit_tests PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(unit_tests PRIVATE TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
add_test(NAME unit_tests COMMAND unit_tests)

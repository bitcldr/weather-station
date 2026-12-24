FetchContent_Declare(lvgl_src URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.6.1.tar.gz
  SOURCE_SUBDIR none)  # built here, so that only our lv_conf.h counts
FetchContent_MakeAvailable(lvgl_src)
find_path(SDL2_INCLUDE SDL2/SDL.h REQUIRED)
find_library(SDL2_LIBRARY SDL2 REQUIRED)
file(GLOB_RECURSE LVGL_SOURCES ${lvgl_src_SOURCE_DIR}/src/*.c)
add_library(lvgl STATIC ${LVGL_SOURCES})
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)
target_include_directories(lvgl SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${lvgl_src_SOURCE_DIR} ${SDL2_INCLUDE})
target_compile_options(lvgl PRIVATE -w)
target_link_libraries(lvgl PUBLIC ${SDL2_LIBRARY})

add_executable(sim main.cpp)
target_link_libraries(sim PRIVATE core lvgl)
target_compile_options(sim PRIVATE -Wall -Wextra -Werror)

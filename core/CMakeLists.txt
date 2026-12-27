if(ESP_PLATFORM)
  idf_component_register(SRC_DIRS src assets INCLUDE_DIRS include PRIV_INCLUDE_DIRS assets REQUIRES lvgl__lvgl PRIV_REQUIRES json
                         EMBED_FILES assets/sounds/birds.adpcm assets/sounds/crickets.adpcm assets/sounds/cozy.adpcm
                                     assets/sounds/fireplace.adpcm assets/sounds/rain.adpcm assets/sounds/thunder.adpcm)
else()
  file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/*.cpp
       ${CMAKE_CURRENT_LIST_DIR}/assets/*.cpp ${CMAKE_CURRENT_LIST_DIR}/assets/*.c)
  add_library(core STATIC ${CORE_SOURCES})
  target_include_directories(core PUBLIC include PRIVATE assets)
  target_compile_definitions(core PRIVATE SOUND_DIR="${CMAKE_CURRENT_LIST_DIR}/assets/sounds")
  target_link_libraries(core PUBLIC lvgl PRIVATE cjson)
  target_compile_options(core PRIVATE -Wall -Wextra -Werror)
endif()

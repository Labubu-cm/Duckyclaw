aux_source_directory(${CMAKE_CURRENT_LIST_DIR} CUSTOM_UI_SRCS)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/image/emmo CUSTOM_IMG_SRCS)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/image/weather CUSTOM_WEATHER_SRCS)

list(APPEND CUSTOM_UI_SRCS ${CUSTOM_IMG_SRCS} ${CUSTOM_WEATHER_SRCS})

target_sources(${EXAMPLE_LIB} PRIVATE ${CUSTOM_UI_SRCS})
target_include_directories(${EXAMPLE_LIB} PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_compile_options(${EXAMPLE_LIB} PRIVATE "-DLV_LVGL_H_INCLUDE_SIMPLE")

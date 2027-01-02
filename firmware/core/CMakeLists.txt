idf_component_register(SRCS "layout.cpp" "render.cpp" "app.cpp" "proto.cpp" "show.cpp" "holiday.cpp" "suggest.cpp" "native.cpp" "stb.c"
                       INCLUDE_DIRS "." REQUIRES json)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -Wno-unused-function -Wno-double-promotion)

cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(FF_SRC_H26X
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_h26x.c
        ${CMAKE_CURRENT_SOURCE_DIR}/reframe_h263.c
        ${CMAKE_CURRENT_SOURCE_DIR}/ff_stubs.c
)

SET(FF_LIB_H26X
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libavcodec.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libavutil.a
)

SET(FF_INCLUDE_H26X
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# these define functions of the C library: the compiler must not turn them into calls to themselves
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/ff_stubs.c PROPERTIES COMPILE_FLAGS "-fno-builtin")

add_filter(ffmpeg-h26x
        "${FF_SRC_H26X}"
        "${FF_LIB_H26X}"
        []
        GPAC_HAS_FFMPEG
        "${FF_INCLUDE_H26X}"
        ""
        "1")

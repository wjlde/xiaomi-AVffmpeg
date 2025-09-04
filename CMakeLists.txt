cmake_minimum_required(VERSION 3.5)
project(TranscodeProject)
add_definitions(-D__STDC_CONSTANT_MACROS)

# 设置 C++11 标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 添加 FFmpeg 头文件目录
include_directories(${CMAKE_SOURCE_DIR}/ffmpeg/include)
include_directories(${CMAKE_SOURCE_DIR}/sonic)
include_directories(${CMAKE_SOURCE_DIR})

# 搜集项目的源文件
set(SOURCES
    demuxer.cpp
    video_decoder.cpp
    audio_decoder.cpp
    audio_encoder.cpp
    video_encoder.cpp
    ringbuffer.cpp
    muxer.cpp 
    transcode.cpp
)


# 添加可执行文件
add_executable(transcode ${SOURCES})

# 添加链接库目录
link_directories(${CMAKE_SOURCE_DIR}/ffmpeg/lib
${CMAKE_SOURCE_DIR}/sonic  )


# 链接 FFmpeg 库和 pthread 库
target_link_libraries(transcode 
    avformat
    avcodec
    avutil
    swscale
    swresample
    avfilter
    x264       # 必须在 avcodec 之后链接
    pthread
    ${CMAKE_SOURCE_DIR}/sonic/libsonic.so
)
# 替换 find_package 部分
set(X264_LIBRARIES "/usr/lib/x86_64-linux-gnu/libx264.so")
target_link_libraries(transcode ${X264_LIBRARIES})


cmake_minimum_required(VERSION 3.16)
project(rcf-network-server VERSION 1.0.0)

set(LIB_SOURCES
    src/http_server.cpp
    src/mjpeg_streamer.cpp
)

set(LIB_HEADERS
    inc/http_server.h
    inc/mjpeg_streamer.h
)

add_library(rcf-network STATIC ${LIB_SOURCES} ${LIB_HEADERS})

target_include_directories(rcf-network
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>
        $<INSTALL_INTERFACE:include>
)

# libjpeg for YUYV→JPEG conversion
find_package(JPEG REQUIRED)

target_link_libraries(rcf-network
    PUBLIC
        Threads::Threads
    PRIVATE
        JPEG::JPEG
)

set_target_properties(rcf-network PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    PUBLIC_HEADER "${LIB_HEADERS}"
)

install(TARGETS rcf-network
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    PUBLIC_HEADER DESTINATION include/rcf-network
)

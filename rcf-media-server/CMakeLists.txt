cmake_minimum_required(VERSION 3.16)
project(rcf-media-server VERSION 1.0.0)

# Source files
set(LIB_SOURCES
    src/h264_encoder.cpp
    src/nal_parser.cpp
)

# Header files
set(LIB_HEADERS
    inc/media_types.h
    inc/h264_encoder.h
    inc/nal_parser.h
    inc/ring_buffer.h
)

# Create static library
add_library(rcf-media STATIC ${LIB_SOURCES} ${LIB_HEADERS})

# Include directories
target_include_directories(rcf-media
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>
        $<INSTALL_INTERFACE:include>
)

# Link camera library (for Frame/PixelFormat types)
target_link_libraries(rcf-media
    PUBLIC
        rcf-camera
        Threads::Threads
)

# Optional x264 software encoder
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(X264 QUIET x264)
endif()

if(X264_FOUND)
    message(STATUS "rcf-media-server: x264 found - software encoding enabled")
    target_compile_definitions(rcf-media PRIVATE HAS_X264=1)
    target_link_libraries(rcf-media PRIVATE ${X264_LIBRARIES})
    target_include_directories(rcf-media PRIVATE ${X264_INCLUDE_DIRS})
else()
    message(STATUS "rcf-media-server: x264 not found - hardware encoding only")
    message(STATUS "  Install libx264-dev for software encoding fallback")
endif()

# Set properties
set_target_properties(rcf-media PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    PUBLIC_HEADER "${LIB_HEADERS}"
)

# Installation
install(TARGETS rcf-media
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    PUBLIC_HEADER DESTINATION include/rcf-media
)

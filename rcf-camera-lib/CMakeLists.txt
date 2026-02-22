cmake_minimum_required(VERSION 3.16)
project(rcf-camera VERSION 1.0.0)

# Source files
set(LIB_SOURCES
    src/v4l2_capture.cpp
)

# Header files
set(LIB_HEADERS
    inc/camera_types.h
    inc/v4l2_capture.h
)

# Create static library
add_library(rcf-camera STATIC ${LIB_SOURCES} ${LIB_HEADERS})

# Include directories
target_include_directories(rcf-camera
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>
        $<INSTALL_INTERFACE:include>
)

# Link libraries
target_link_libraries(rcf-camera
    PUBLIC
        Threads::Threads
)

# Set properties
set_target_properties(rcf-camera PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    PUBLIC_HEADER "${LIB_HEADERS}"
)

# Installation
install(TARGETS rcf-camera
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    PUBLIC_HEADER DESTINATION include/rcf-camera
)

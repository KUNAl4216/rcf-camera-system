cmake_minimum_required(VERSION 3.16)
project(rcf-libconfig VERSION 1.0.0)

# Source files
set(LIB_SOURCES
    libconfig/src/config_manager.cpp
)

# Header files
set(LIB_HEADERS
    libconfig/inc/config_common.h
    libconfig/inc/config_manager.h
)

# Create static library
add_library(rcf-libconfig STATIC ${LIB_SOURCES} ${LIB_HEADERS})

# Include directories
target_include_directories(rcf-libconfig
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libconfig/inc>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_SOURCE_DIR}/external
)

# Link libraries
target_link_libraries(rcf-libconfig
    PUBLIC
        Threads::Threads
)

# Set properties
set_target_properties(rcf-libconfig PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    PUBLIC_HEADER "${LIB_HEADERS}"
)

# Installation
install(TARGETS rcf-libconfig
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    PUBLIC_HEADER DESTINATION include/rcf-libconfig
)

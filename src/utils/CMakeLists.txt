# src/utils/CMakeLists.txt
# Placeholder for shared utilities or helper functions for UAV simulation.
# Starts as an INTERFACE library, can easily evolve into STATIC when sources are added.

cmake_minimum_required(VERSION 3.10)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ----------------------------------------------------------------------
# Step 1: Detect if any .cc or .cpp files exist in this directory
# ----------------------------------------------------------------------
file(GLOB UTILS_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/*.cc" "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

if(UTILS_SRCS)
    # ------------------------------------------------------------------
    # If there are actual sources, build a STATIC library
    # ------------------------------------------------------------------
    add_library(uav_utils STATIC ${UTILS_SRCS})

    message(STATUS "uav_utils: building static library with sources: ${UTILS_SRCS}")
else()
    # ------------------------------------------------------------------
    # Otherwise, create an INTERFACE target for include propagation
    # ------------------------------------------------------------------
    add_library(uav_utils INTERFACE)
    message(STATUS "uav_utils: building as INTERFACE (no source files found)")
endif()

# ----------------------------------------------------------------------
# Public include directories
# ----------------------------------------------------------------------
target_include_directories(uav_utils
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include/uav/utils>
)

# ----------------------------------------------------------------------
# ns-3 include linkage (safe even if variable not set)
# ----------------------------------------------------------------------
if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
    target_include_directories(uav_utils INTERFACE ${NS3_INCLUDE_DIRS})
endif()

# ----------------------------------------------------------------------
# Optional alias target for convenience
# ----------------------------------------------------------------------
add_library(uav::utils ALIAS uav_utils)

# ----------------------------------------------------------------------
# Installation (only if not INTERFACE)
# ----------------------------------------------------------------------
if(UTILS_SRCS)
    install(TARGETS uav_utils
        ARCHIVE DESTINATION lib
        LIBRARY DESTINATION lib
        RUNTIME DESTINATION bin
    )
    # Install any public headers that exist
    file(GLOB UTILS_HDRS "${CMAKE_CURRENT_SOURCE_DIR}/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp")
    if(UTILS_HDRS)
        install(FILES ${UTILS_HDRS} DESTINATION include/uav/utils)
    endif()
endif()

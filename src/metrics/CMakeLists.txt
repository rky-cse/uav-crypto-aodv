# src/metrics/CMakeLists.txt
# Build configuration for the MetricsCollector component

cmake_minimum_required(VERSION 3.10)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources / headers
set(METRICS_SRCS
    metrics_collector.cc
)

set(METRICS_HDRS
    metrics_collector.h
)

# Build as a static library for linking into the simulator
add_library(uav_metrics STATIC ${METRICS_SRCS})

# Public include dirs so consumers can include "metrics/metrics_collector.h"
target_include_directories(uav_metrics
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/uav/metrics>
)

# If project exported NS3 include dir variable, expose it to consumers
if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
  target_include_directories(uav_metrics PUBLIC ${NS3_INCLUDE_DIRS})
endif()

# Link against ns-3:
# Prefer the imported target ns3::ns3 (modern CMake), fall back to NS3_LIBRARIES string if present.
if(TARGET ns3::ns3)
  target_link_libraries(uav_metrics
    PUBLIC
      ns3::ns3
  )
elseif(DEFINED NS3_LIBRARIES AND NS3_LIBRARIES)
  target_link_libraries(uav_metrics
    PUBLIC
      ${NS3_LIBRARIES}
  )
else()
  message(WARNING "uav_metrics: ns-3 not found as imported target and NS3_LIBRARIES is empty. Linking may fail.")
endif()

# Provide a namespaced alias for convenience inside the superproject
add_library(uav::metrics ALIAS uav_metrics)

# Installation
install(TARGETS uav_metrics
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

install(FILES ${METRICS_HDRS} DESTINATION include/uav/metrics)

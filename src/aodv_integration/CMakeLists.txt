# src/aodv_integration/CMakeLists.txt
# Integrates extended AODV helper for UAV simulations

cmake_minimum_required(VERSION 3.10)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources and headers
set(AODV_EXT_SRCS
    aodv_helper_ext.cc
)

set(AODV_EXT_HDRS
    aodv_helper_ext.h
)

# Build as a static library
add_library(uav_aodv_ext STATIC ${AODV_EXT_SRCS})

# Public include dirs so consumers can do #include "aodv_integration/aodv_helper_ext.h"
target_include_directories(uav_aodv_ext
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/uav/aodv_integration>
)

# If project exported NS3 include dir variable, expose it to consumers
if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
  target_include_directories(uav_aodv_ext PUBLIC ${NS3_INCLUDE_DIRS})
endif()

# Link against ns-3:
# Prefer the imported target ns3::ns3 (modern CMake), fall back to NS3_LIBRARIES string if present.
if(TARGET ns3::ns3)
  target_link_libraries(uav_aodv_ext
    PUBLIC
      ns3::ns3
  )
elseif(DEFINED NS3_LIBRARIES AND NS3_LIBRARIES)
  target_link_libraries(uav_aodv_ext
    PUBLIC
      ${NS3_LIBRARIES}
  )
else()
  message(WARNING "uav_aodv_ext: ns-3 not found as imported target and NS3_LIBRARIES is empty. Linking may fail.")
endif()

# Optionally expose an alias target for ease-of-use inside the superproject
add_library(uav::aodv ALIAS uav_aodv_ext)

# Installation
install(TARGETS uav_aodv_ext
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

install(FILES ${AODV_EXT_HDRS} DESTINATION include/uav/aodv_integration)

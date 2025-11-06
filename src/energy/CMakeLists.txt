# src/energy/CMakeLists.txt
cmake_minimum_required(VERSION 3.10)
project(uav_energy_module)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ensure PIC for static libs that will be linked into shared/exes
set_property(GLOBAL PROPERTY POSITION_INDEPENDENT_CODE ON)

# Source files
set(ENERGY_SRCS
    energy_helper.cc
)

# Create the static library
add_library(uav_energy STATIC ${ENERGY_SRCS})

# Put archives into a predictable location inside the top-level build dir
# (so we can easily reference ../lib/libuav_energy.a)
set_target_properties(uav_energy PROPERTIES
  ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
  LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# Public include directories (so consumers inherit them)
target_include_directories(uav_energy
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Link publicly to uav::ns3 (or fallback to NS3_LIBRARIES). This propagates
# ns-3 link libs to consumers of uav_energy.
if(TARGET uav::ns3)
  target_link_libraries(uav_energy PUBLIC uav::ns3)
elseif(DEFINED NS3_LIBRARIES AND NS3_LIBRARIES)
  target_link_libraries(uav_energy PUBLIC ${NS3_LIBRARIES})
  if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
    target_include_directories(uav_energy PUBLIC ${NS3_INCLUDE_DIRS})
  endif()
else()
  message(WARNING "uav_energy: no ns-3 link target discovered; consumers must link ns-3 manually.")
endif()

# propagate any extra libs like libsodium if present
if(DEFINED _EXTRA_LINK_LIBS AND _EXTRA_LINK_LIBS)
  target_link_libraries(uav_energy PUBLIC ${_EXTRA_LINK_LIBS})
endif()

# alias
add_library(uav::energy ALIAS uav_energy)

# small configure-time message
message(STATUS "uav_energy: archive output -> ${CMAKE_BINARY_DIR}/lib/libuav_energy.a")

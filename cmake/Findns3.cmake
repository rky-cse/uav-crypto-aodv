#
# Findns3.cmake - look for ns-3 in a build directory only.
#
# Usage:
#   cmake -DNS3_BUILD_DIR=/home/rky_cse/ns-3.46/build ..
#   find_package(ns3 REQUIRED)
#

# Default build dir if user did not pass one
if(NOT DEFINED NS3_BUILD_DIR)
  set(NS3_BUILD_DIR "/home/${CMAKE_HOST_SYSTEM_PROCESSOR}" CACHE PATH "Path to ns-3 build directory (containing ns3Config.cmake / ns3Targets.cmake)")
endif()

# Allow override from command line, but also try common default
if(NOT DEFINED NS3_BUILD_DIR OR NS3_BUILD_DIR STREQUAL "")
  set(NS3_BUILD_DIR "/home/${USER}/ns-3.46/build")
endif()

message(STATUS "Findns3: checking build dir: ${NS3_BUILD_DIR}")

set(NS3_FOUND FALSE)
set(NS3_INCLUDE_DIRS "")
set(NS3_LIBRARIES "")

# 1) Prefer exported cmake config in the build dir
set(_cfg1 "${NS3_BUILD_DIR}/ns3Config.cmake")
set(_targets1 "${NS3_BUILD_DIR}/ns3Targets.cmake")

if(EXISTS "${_cfg1}")
  message(STATUS "Findns3: including ${_cfg1}")
  include("${_cfg1}")
  # if ns3Targets.cmake exists include it too (some ns-3 build write separate targets file)
  if(EXISTS "${_targets1}")
    message(STATUS "Findns3: including targets ${_targets1}")
    include("${_targets1}")
  endif()
  set(NS3_FOUND TRUE)
  # try to set include dir if not exported
  if(NOT DEFINED NS3_INCLUDE_DIRS OR NS3_INCLUDE_DIRS STREQUAL "")
    # guess include dir: parent-of-build/../include or parent-of-build/../
    get_filename_component(_build_root "${NS3_BUILD_DIR}" DIRECTORY)
    if(EXISTS "${_build_root}/include")
      set(NS3_INCLUDE_DIRS "${_build_root}/include")
    elseif(EXISTS "${_build_root}/ns3")
      set(NS3_INCLUDE_DIRS "${_build_root}")
    endif()
  endif()
endif()

# 2) If no CMake export was found or no targets created, fallback to scanning libs in build/lib or build
if(NOT NS3_FOUND)
  message(STATUS "Findns3: exported cmake files not found. Scanning ${NS3_BUILD_DIR} for ns-3 libs...")

  # possible lib dirs
  set(_libdirs "${NS3_BUILD_DIR}/lib" "${NS3_BUILD_DIR}" "${NS3_BUILD_DIR}/build/lib" "${NS3_BUILD_DIR}/lib64")

  foreach(_ld IN LISTS _libdirs)
    if(EXISTS "${_ld}")
      file(GLOB _found "${_ld}/libns3*.so" "${_ld}/libns3*.a" "${_ld}/ns3*.so" "${_ld}/ns3*.a")
      if(_found)
        list(GET _found 0 _firstlib)
        message(STATUS "Findns3: found ns-3 library: ${_firstlib}")
        # try to infer include dir from one level up of build dir
        get_filename_component(_build_root "${NS3_BUILD_DIR}" DIRECTORY)
        if(EXISTS "${_build_root}/include")
          set(_inc "${_build_root}/include")
        elseif(EXISTS "${_build_root}/ns3")
          set(_inc "${_build_root}")
        else()
          set(_inc "")
        endif()

        # create an imported target for convenience
        add_library(ns3::ns3 STATIC IMPORTED)
        set_target_properties(ns3::ns3 PROPERTIES IMPORTED_LOCATION "${_firstlib}")
        if(NOT _inc STREQUAL "")
          target_include_directories(ns3::ns3 INTERFACE "${_inc}")
          set(NS3_INCLUDE_DIRS "${_inc}")
        endif()
        set(NS3_LIBRARIES "${_firstlib}")
        set(NS3_FOUND TRUE)
        break()
      endif()
    endif()
  endforeach()
endif()

# Export final variables to parent scope so callers see them
set(NS3_FOUND ${NS3_FOUND} CACHE INTERNAL "Whether ns-3 was found")
set(NS3_BUILD_DIR "${NS3_BUILD_DIR}" CACHE INTERNAL "ns-3 build directory found")
if(DEFINED NS3_INCLUDE_DIRS AND NOT NS3_INCLUDE_DIRS STREQUAL "")
  set(NS3_INCLUDE_DIRS "${NS3_INCLUDE_DIRS}" CACHE INTERNAL "ns-3 include dirs")
endif()
if(DEFINED NS3_LIBRARIES AND NOT NS3_LIBRARIES STREQUAL "")
  set(NS3_LIBRARIES "${NS3_LIBRARIES}" CACHE INTERNAL "ns-3 libraries")
endif()

if(NS3_FOUND)
  message(STATUS "Findns3: ns-3 detected. NS3_BUILD_DIR='${NS3_BUILD_DIR}'")
else()
  message(WARNING "Findns3: could not find ns-3 in ${NS3_BUILD_DIR}. Please ensure you passed -DNS3_BUILD_DIR=/path/to/ns-3/build")
endif()

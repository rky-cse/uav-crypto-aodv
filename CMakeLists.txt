cmake_minimum_required(VERSION 3.16)
project(uav_crypto_aodv LANGUAGES CXX)

# ---------------------------------------------------------------------
# Global configuration
# ---------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)   # build libraries as PIC by default
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(WITH_LIBSODIUM "Enable libsodium backend" ON)
option(WITH_OPENSSL   "Enable OpenSSL backend" OFF)

# If some static dependency is non-PIC, you can disable PIE for executables:
option(DISABLE_PIE_EXECUTABLES "Add -fno-pie / -no-pie to executables (workaround for DT_TEXTREL link errors)" OFF)

# ---------------------------------------------------------------------
# Helper: small wrapper to add executables that optionally disable PIE
# Usage: add_uav_executable(<name> <sources...>)
# ---------------------------------------------------------------------
function(add_uav_executable tgt)
  # collect sources
  cmake_parse_arguments(ARG "" "" "SOURCES" ${ARGN})
  # fallback: if user passed sources as rest args, handle both styles
  if(ARG_SOURCES)
    add_executable(${tgt} ${ARG_SOURCES})
  else()
    # assume remaining args after tgt are sources
    list(GET ARGN 0 dummy)
    add_executable(${tgt} ${ARGN})
  endif()

  # apply no-pie flags if requested (GNU/Clang)
  if(DISABLE_PIE_EXECUTABLES AND (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang"))
    target_compile_options(${tgt} PRIVATE -fno-pie)
    # target_link_options requires CMake >= 3.13
    if(POLICY CMP0076)
      target_link_options(${tgt} PRIVATE -no-pie)
    else()
      # fallback for older policy: set LINK_FLAGS property
      set_target_properties(${tgt} PROPERTIES LINK_FLAGS "-no-pie")
    endif()
  endif()

  # -------------------------------------------------------------------
  # ADDED: ensure every executable links to ns-3 (uav::ns3) and any extra libs
  # Also set RPATH so runtime finds ns-3 .so in NS3_BUILD_DIR/lib
  # -------------------------------------------------------------------
  if(TARGET uav::ns3)
    target_link_libraries(${tgt} PRIVATE uav::ns3)
  endif()

  if(TARGET uav::extra)
    target_link_libraries(${tgt} PRIVATE uav::extra)
  endif()

  # If NS3_BUILD_DIR resolved set rpath so the executable can find the shared libs at runtime
  if(DEFINED NS3_BUILD_DIR AND NS3_BUILD_DIR)
    set_target_properties(${tgt} PROPERTIES
      BUILD_RPATH "${NS3_BUILD_DIR}/lib"
      INSTALL_RPATH "${NS3_BUILD_DIR}/lib"
    )
  endif()
endfunction()

# ---------------------------------------------------------------------
# Add custom finders
# ---------------------------------------------------------------------
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# ---------------------------------------------------------------------
# Locate ns-3 (allow override via -DNS3_BUILD_DIR=...)
# ---------------------------------------------------------------------
if(NOT DEFINED NS3_BUILD_DIR OR NS3_BUILD_DIR STREQUAL "")
  set(_guess_paths
    "/home/${USER}/ns-3.46/build"
    "/home/${USER}/ns-3.46/cmake-cache"
    "${CMAKE_SOURCE_DIR}/../ns-3.46/build"
    "/opt/ns-3/build"
  )
  foreach(_p IN LISTS _guess_paths)
    if(EXISTS "${_p}")
      set(NS3_BUILD_DIR "${_p}")
      break()
    endif()
  endforeach()
endif()

if(DEFINED NS3_BUILD_DIR)
  set(NS3_BUILD_DIR "${NS3_BUILD_DIR}" CACHE PATH "Path to ns-3 build directory (contains ns3Config.cmake / ns3Targets.cmake)")
  list(APPEND CMAKE_PREFIX_PATH "${NS3_BUILD_DIR}")
endif()

find_package(ns3 REQUIRED)

message(STATUS "---- ns-3 detection ----")
message(STATUS "NS3_FOUND: ${NS3_FOUND}")
message(STATUS "NS3_BUILD_DIR: ${NS3_BUILD_DIR}")
message(STATUS "NS3_INCLUDE_DIRS (finder): ${NS3_INCLUDE_DIRS}")
message(STATUS "NS3_LIBRARIES (finder): ${NS3_LIBRARIES}")
if(TARGET ns3::ns3)
  message(STATUS "Imported target ns3::ns3 found - will use its include/link properties.")
else()
  message(STATUS "Imported target ns3::ns3 NOT found - will fall back to NS3_BUILD_DIR include.")
endif()
message(STATUS "------------------------")

if(NOT NS3_FOUND)
  message(FATAL_ERROR "ns-3 not found. Please set -DNS3_BUILD_DIR=/path/to/ns-3.46/build or ensure Findns3.cmake can detect it.")
endif()

# ---------------------------------------------------------------------
# ADDED: If find_package didn't set NS3_LIBRARIES, try to collect libns3*.so
# This helps when ns-3 is built as shared libs (libns3.*.so).
# ---------------------------------------------------------------------
if(NOT DEFINED NS3_LIBRARIES OR NS3_LIBRARIES STREQUAL "")
  if(DEFINED NS3_BUILD_DIR AND IS_DIRECTORY "${NS3_BUILD_DIR}/lib")
    file(GLOB NS3_SHARED_SO "${NS3_BUILD_DIR}/lib/libns3*.so" "${NS3_BUILD_DIR}/lib/libns3*.so.*")
    if(NS3_SHARED_SO)
      message(STATUS "Found ns-3 shared libs in ${NS3_BUILD_DIR}/lib")
      # preserve order: core, network, internet, mobility, wifi, energy, applications, etc.
      # We'll sort them to put core first (best-effort)
      list(SORT NS3_SHARED_SO)
      set(NS3_LIBRARIES ${NS3_SHARED_SO} CACHE INTERNAL "ns-3 shared libs discovered in NS3_BUILD_DIR/lib")
    else()
      message(WARNING "No libns3*.so files found in ${NS3_BUILD_DIR}/lib")
    endif()
  endif()
endif()

# ---------------------------------------------------------------------
# Determine best ns-3 include dir by searching for an indicator header
# ---------------------------------------------------------------------
set(_ns3_search_candidates)

# 1) include INTERFACE_INCLUDE_DIRECTORIES from imported target (if any)
if(TARGET ns3::ns3)
  get_target_property(_inc_dirs ns3::ns3 INTERFACE_INCLUDE_DIRECTORIES)
  if(_inc_dirs)
    list(APPEND _ns3_search_candidates ${_inc_dirs})
  endif()
endif()

# 2) add finder-provided and build paths
if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
  list(APPEND _ns3_search_candidates "${NS3_INCLUDE_DIRS}")
endif()
if(DEFINED NS3_BUILD_DIR AND NS3_BUILD_DIR)
  list(APPEND _ns3_search_candidates
    "${NS3_BUILD_DIR}/include"
    "${NS3_BUILD_DIR}"
    "${NS3_BUILD_DIR}/../include"
    "${NS3_BUILD_DIR}/../"
  )
endif()

# 3) standard guesses relative to project and home
list(APPEND _ns3_search_candidates
  "${CMAKE_SOURCE_DIR}/../ns-3.46/build/include"
  "${CMAKE_SOURCE_DIR}/../ns-3.46/build"
  "/home/${USER}/ns-3.46/build"
  "/home/${USER}/ns-3.46/include"
  "/home/${USER}/ns-3.46"
)

# Now find a candidate that contains ns3/core-module.h (or basic-energy-source.h)
set(_resolved_ns3_inc "")

foreach(_cand IN LISTS _ns3_search_candidates)
  if(_cand AND EXISTS "${_cand}")
    if(EXISTS "${_cand}/ns3/core-module.h")
      set(_resolved_ns3_inc "${_cand}")
      break()
    endif()
    if(EXISTS "${_cand}/include/ns3/core-module.h")
      set(_resolved_ns3_inc "${_cand}/include")
      break()
    endif()
    if(EXISTS "${_cand}/include/core-module.h")
      set(_resolved_ns3_inc "${_cand}/include")
      break()
    endif()
    # fallback check for energy header
    if(EXISTS "${_cand}/ns3/basic-energy-source.h")
      set(_resolved_ns3_inc "${_cand}")
      break()
    endif()
  endif()
endforeach()

if(_resolved_ns3_inc)
  message(STATUS "Resolved ns-3 include root: ${_resolved_ns3_inc}")
  include_directories(BEFORE "${_resolved_ns3_inc}")
else()
  message(WARNING "Could not automatically resolve ns-3 include root. Candidates tried: ${_ns3_search_candidates}")
  message(WARNING "If compilation fails, run: find /home/${USER}/ns-3-*/ -name core-module.h -print and set -DNS3_BUILD_DIR or -DNS3_INCLUDE_DIRS accordingly")
endif()

# Always add our project's src directory for project-local includes
include_directories(BEFORE "${CMAKE_SOURCE_DIR}/src")

# Export resolved vars for subprojects
set(NS3_INCLUDE_DIRS "${_resolved_ns3_inc}" CACHE INTERNAL "Resolved ns-3 include dir used by this build")
set(NS3_LIBRARIES "${NS3_LIBRARIES}" CACHE INTERNAL "ns-3 libraries (exported by finder)")
set(NS3_BUILD_DIR "${NS3_BUILD_DIR}" CACHE INTERNAL "ns-3 build dir")

if(TARGET ns3::ns3)
  message(STATUS "Will link with imported ns-3 target ns3::ns3 where requested.")
else()
  message(STATUS "Imported ns-3 target not available; subprojects will link against NS3_LIBRARIES.")
endif()

# ---------------------------------------------------------------------
# Find optional system deps
# ---------------------------------------------------------------------
find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
  if(WITH_LIBSODIUM)
    pkg_check_modules(LIBSODIUM libsodium QUIET)
    if(LIBSODIUM_FOUND)
      message(STATUS "libsodium found: ${LIBSODIUM_VERSION}")
      # Prefer shared libs; expose include dirs & link libs
      include_directories(BEFORE ${LIBSODIUM_INCLUDE_DIRS})
      # prefer pkg-config libs list; ensure it's used as PUBLIC link by consumers if consumed as global
      list(APPEND _EXTRA_LINK_LIBS ${LIBSODIUM_LIBRARIES})
      set(LIBSODIUM_PKG_FOUND TRUE)
    else()
      message(WARNING "libsodium not found by pkg-config. Set WITH_LIBSODIUM=OFF to skip building libsodium backend or install libsodium-dev.")
      set(LIBSODIUM_PKG_FOUND FALSE)
    endif()
  endif()
else()
  message(WARNING "pkg-config not found; libsodium detection via pkg-config skipped.")
  set(LIBSODIUM_PKG_FOUND FALSE)
endif()

if(WITH_OPENSSL)
  find_package(OpenSSL QUIET)
  if(OpenSSL_FOUND)
    message(STATUS "OpenSSL found: ${OpenSSL_VERSION}")
    list(APPEND _EXTRA_LINK_LIBS OpenSSL::Crypto OpenSSL::SSL)
  else()
    message(WARNING "OpenSSL not found. OpenSSL backend will fail unless available.")
  endif()
endif()

# Pass libs found to global variable so subprojects can link against them if needed
if(LIBSODIUM_PKG_FOUND)
  set(UAV_LIBSODIUM_LIBS ${LIBSODIUM_LIBRARIES} CACHE INTERNAL "libsodium libs from pkg-config")
  set(UAV_LIBSODIUM_INCLUDE_DIRS ${LIBSODIUM_INCLUDE_DIRS} CACHE INTERNAL "libsodium include dirs")
endif()

# ---------------------------------------------------------------------
# Make a canonical ns-3 / extra interface target for subprojects
# ---------------------------------------------------------------------
# If ns3::ns3 exists, alias it; otherwise create an INTERFACE target that
# exposes NS3 include dirs and link libraries.
if(TARGET ns3::ns3)
  add_library(uav::ns3 ALIAS ns3::ns3)
else()
  add_library(uav_ns3 INTERFACE)
  if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
    target_include_directories(uav_ns3 INTERFACE ${NS3_INCLUDE_DIRS})
  endif()
  if(DEFINED NS3_LIBRARIES AND NS3_LIBRARIES)
    # NS3_LIBRARIES might contain full-path .so files found above; link them
    target_link_libraries(uav_ns3 INTERFACE ${NS3_LIBRARIES})
  endif()
  add_library(uav::ns3 ALIAS uav_ns3)
endif()

# Create an interface target for extra system libs (libsodium/OpenSSL) if any.
# We create a normal target 'uav_extra' then add an alias 'uav::extra' so other
# subprojects can link using the nice names (uav::extra).
if(DEFINED _EXTRA_LINK_LIBS AND _EXTRA_LINK_LIBS)
  add_library(uav_extra INTERFACE)
  target_link_libraries(uav_extra INTERFACE ${_EXTRA_LINK_LIBS})
  # Create an alias so callers can use uav::extra
  add_library(uav::extra ALIAS uav_extra)
endif()


# ---------------------------------------------------------------------
# Add subdirectories (if present)
# ---------------------------------------------------------------------
function(_add_sub_if_exists relpath)
  if(EXISTS "${CMAKE_SOURCE_DIR}/${relpath}/CMakeLists.txt")
    add_subdirectory("${CMAKE_SOURCE_DIR}/${relpath}" "${relpath}")
  else()
    message(STATUS "Skipping missing subdirectory: ${relpath}")
  endif()
endfunction()

_add_sub_if_exists("src/crypto")
_add_sub_if_exists("src/auth")
_add_sub_if_exists("src/energy")
_add_sub_if_exists("src/aodv_integration")
_add_sub_if_exists("src/metrics")
_add_sub_if_exists("src/utils")
_add_sub_if_exists("src/main")

# ---------------------------------------------------------------------
# Convenience aliases (if targets created in subprojects)
# ---------------------------------------------------------------------
if(TARGET crypto_backends)
  add_library(uav::crypto ALIAS crypto_backends)
endif()
if(TARGET auth_protocol)
  add_library(uav::auth ALIAS auth_protocol)
endif()
if(TARGET uav_energy)
  add_library(uav::energy ALIAS uav_energy)
endif()
if(TARGET uav_metrics)
  add_library(uav::metrics ALIAS uav_metrics)
endif()
if(TARGET uav_aodv_ext)
  add_library(uav::aodv ALIAS uav_aodv_ext)
endif()

# ---------------------------------------------------------------------
# Helpful configure-time output
# ---------------------------------------------------------------------
message(STATUS "Project configured: ${PROJECT_NAME}")
message(STATUS " - C++ standard: ${CMAKE_CXX_STANDARD}")
message(STATUS " - Build type:   ${CMAKE_BUILD_TYPE}")
message(STATUS " - WITH_LIBSODIUM: ${WITH_LIBSODIUM}")
message(STATUS " - WITH_OPENSSL:   ${WITH_OPENSSL}")
message(STATUS " - DISABLE_PIE_EXECUTABLES: ${DISABLE_PIE_EXECUTABLES}")
if(LIBSODIUM_PKG_FOUND)
  message(STATUS " - libsodium includes: ${LIBSODIUM_INCLUDE_DIRS}")
  message(STATUS " - libsodium libs: ${LIBSODIUM_LIBRARIES}")
endif()

# make _EXTRA_LINK_LIBS available for subprojects (if any)
set(_EXTRA_LINK_LIBS ${_EXTRA_LINK_LIBS} CACHE INTERNAL "Extra link libs discovered by top-level CMake (e.g., libsodium/openSSL)")

# End of top-level CMake

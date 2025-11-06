# src/CMakeLists.txt
cmake_minimum_required(VERSION 3.16)

# Ensure our project's cmake modules are visible (root/cmake/Findns3.cmake)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")

# Try to locate ns-3. Caller can set -DNS3_BUILD_DIR to help the finder.
# The top-level CMake may have already set NS3_BUILD_DIR and NS3_LIBRARIES in the cache,
# but calling find_package here is harmless and ensures variables are present.
find_package(ns3 REQUIRED QUIET)

message(STATUS "[src] NS3_FOUND: ${NS3_FOUND}")
message(STATUS "[src] NS3_BUILD_DIR: ${NS3_BUILD_DIR}")
if(DEFINED NS3_INCLUDE_DIRS)
  message(STATUS "[src] NS3_INCLUDE_DIRS: ${NS3_INCLUDE_DIRS}")
endif()
if(DEFINED NS3_LIBRARIES AND NS3_LIBRARIES)
  message(STATUS "[src] NS3_LIBRARIES: ${NS3_LIBRARIES}")
endif()

# -------------------------------------------------------------------------
# Fallback discovery: if find_package didn't populate NS3_LIBRARIES,
# try to discover shared libns3*.so in ${NS3_BUILD_DIR}/lib
# -------------------------------------------------------------------------
if(NOT (DEFINED NS3_LIBRARIES AND NS3_LIBRARIES))
  if(DEFINED NS3_BUILD_DIR AND IS_DIRECTORY "${NS3_BUILD_DIR}/lib")
    file(GLOB NS3_SHARED_SO RELATIVE "${NS3_BUILD_DIR}/lib" "${NS3_BUILD_DIR}/lib/libns3*.so" "${NS3_BUILD_DIR}/lib/libns3*.so.*")
    if(NS3_SHARED_SO)
      # Create full-path list and preserve a predictable order (best-effort)
      set(_ns3_so_fullpaths "")
      foreach(_so IN LISTS NS3_SHARED_SO)
        list(APPEND _ns3_so_fullpaths "${NS3_BUILD_DIR}/lib/${_so}")
      endforeach()
      # sort to get deterministic order (core usually sorts earlier)
      list(SORT _ns3_so_fullpaths)
      set(NS3_LIBRARIES ${_ns3_so_fullpaths} CACHE INTERNAL "Discovered ns-3 shared libs from NS3_BUILD_DIR/lib")
      message(STATUS "[src] Discovered ns-3 shared libs: ${NS3_LIBRARIES}")
    else()
      message(WARNING "[src] No libns3*.so discovered in ${NS3_BUILD_DIR}/lib; NS3_LIBRARIES remains empty.")
    endif()
  else()
    message(STATUS "[src] NS3_BUILD_DIR not set or ${NS3_BUILD_DIR}/lib missing; skipping auto-discovery of ns-3 .so files.")
  endif()
endif()

# -------------------------------------------------------------------------
# Provide a canonical link target or list subprojects can use:
# - If imported target ns3::ns3 exists, alias it as uav::ns3.
# - Otherwise create an INTERFACE target uav_ns3 that provides include dirs
#   and links the discovered NS3_LIBRARIES (full-path .so or libs from finder).
# -------------------------------------------------------------------------
if(TARGET ns3::ns3)
  add_library(uav::ns3 ALIAS ns3::ns3)
  message(STATUS "[src] Using imported ns3::ns3 target (aliased to uav::ns3).")
else()
  add_library(uav_ns3 INTERFACE)
  if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
    target_include_directories(uav_ns3 INTERFACE ${NS3_INCLUDE_DIRS})
    message(STATUS "[src] uav_ns3 will add include dirs: ${NS3_INCLUDE_DIRS}")
  else()
    # Try a few sane include guesses relative to NS3_BUILD_DIR
    if(DEFINED NS3_BUILD_DIR AND IS_DIRECTORY "${NS3_BUILD_DIR}/include")
      target_include_directories(uav_ns3 INTERFACE "${NS3_BUILD_DIR}/include")
      message(STATUS "[src] uav_ns3 will add guessed include dir: ${NS3_BUILD_DIR}/include")
    endif()
  endif()

  if(DEFINED NS3_LIBRARIES AND NS3_LIBRARIES)
    # NS3_LIBRARIES may be a list of full-path .so files or linker names from Findns3
    target_link_libraries(uav_ns3 INTERFACE ${NS3_LIBRARIES})
    message(STATUS "[src] uav_ns3 will link to NS3_LIBRARIES: ${NS3_LIBRARIES}")
  else()
    message(WARNING "[src] NS3_LIBRARIES not defined; uav_ns3 will not provide link libraries. Subprojects must link ns-3 manually.")
  endif()
  add_library(uav::ns3 ALIAS uav_ns3)
endif()

# -------------------------------------------------------------------------
# Export extra link libs discovered by top-level CMake (libsodium/OpenSSL)
# Top-level sets _EXTRA_LINK_LIBS into the cache when found.
# -------------------------------------------------------------------------
if(DEFINED _EXTRA_LINK_LIBS AND _EXTRA_LINK_LIBS)
  add_library(uav_extra INTERFACE)
  target_link_libraries(uav_extra INTERFACE ${_EXTRA_LINK_LIBS})
  add_library(uav::extra ALIAS uav_extra)
  message(STATUS "[src] Extra libraries available (uav::extra): ${_EXTRA_LINK_LIBS}")
else()
  # create an empty variable so subprojects can safely refer to UAV_EXTRA_LINK_LIBS
  set(UAV_EXTRA_LINK_LIBS "" CACHE INTERNAL "No extra link libs discovered")
endif()

# Expose resolved include roots to subprojects as a cache variable
if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
  set(UAV_NS3_INCLUDE_DIRS ${NS3_INCLUDE_DIRS} CACHE INTERNAL "ns-3 include dirs (from find)")
elseif(DEFINED NS3_BUILD_DIR)
  # try to set a reasonable include guess if not found earlier
  if(EXISTS "${NS3_BUILD_DIR}/include")
    set(UAV_NS3_INCLUDE_DIRS "${NS3_BUILD_DIR}/include" CACHE INTERNAL "ns-3 include dir (guessed)")
  endif()
endif()

# -------------------------------------------------------------------------
# Convenience: make uav::ns3 the canonical thing subprojects should link.
# Subprojects can do:
#   target_link_libraries(my_target PRIVATE uav::ns3)
# and they will get includes & link libs (if available).
# -------------------------------------------------------------------------
message(STATUS "[src] uav::ns3 alias ready for subprojects.")

# -------------------------------------------------------------------------
# Ensure project-wide include of the src/ tree so private includes resolve.
# Only set on the concrete INTERFACE target (not on alias to imported ns3::ns3).
# -------------------------------------------------------------------------
if(TARGET uav_ns3)
  target_include_directories(uav_ns3 INTERFACE "${CMAKE_SOURCE_DIR}")
else()
  message(STATUS "[src] ns3 is provided as an imported target (ns3::ns3). Ensure it exposes include directories or submodules add project-local includes explicitly.")
endif()

# -------------------------------------------------------------------------
# Add module subdirectories (each module should create a target named using
# the uav::<module> convention). If a module is optional/missing we skip it.
# -------------------------------------------------------------------------
macro(_add_sub_if_exists subdir)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/${subdir}")
  else()
    message(STATUS "[src] Skipping missing module: ${subdir}")
  endif()
endmacro()

_add_sub_if_exists(crypto)
_add_sub_if_exists(auth)
_add_sub_if_exists(energy)
_add_sub_if_exists(aodv_integration)
_add_sub_if_exists(metrics)
_add_sub_if_exists(utils)
_add_sub_if_exists(main)

# -------------------------------------------------------------------------
# Compatibility aliases: if older module target names are present, create
# uav::... aliases so other parts of the code can use the modern names.
# -------------------------------------------------------------------------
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

message(STATUS "[src] src/CMakeLists configured. Subprojects added if present.")

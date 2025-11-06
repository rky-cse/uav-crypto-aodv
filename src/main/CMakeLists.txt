# src/main/CMakeLists.txt
# Build the scenario executables (scenario_auth_to_bs, scenario_p2p_encrypted)
cmake_minimum_required(VERSION 3.10)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -------------------------------------------------------------------------
# Sources
# -------------------------------------------------------------------------
set(MAIN_SRCS
    scenario_auth_to_bs.cc
    scenario_p2p_encrypted.cc
)

# -------------------------------------------------------------------------
# Create executables
# -------------------------------------------------------------------------
add_executable(scenario_auth_to_bs scenario_auth_to_bs.cc)
add_executable(scenario_p2p_encrypted scenario_p2p_encrypted.cc)

# Include parent src directory so includes like "crypto/backend_libsodium.h" work
target_include_directories(scenario_auth_to_bs
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/..
)
target_include_directories(scenario_p2p_encrypted
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/..
)

# -------------------------------------------------------------------------
# ENERGY: ensure the energy module (static lib or target) is linked first.
# -------------------------------------------------------------------------
if(TARGET uav::energy)
  set(_energy_link uav::energy)
else()
  set(_energy_link ${CMAKE_BINARY_DIR}/lib/libuav_energy.a)
endif()

# -------------------------------------------------------------------------
# Discover ns-3 libs to link. Prefer an imported target (ns3::ns3 / uav::ns3).
# If unavailable, build a deterministic list of common libns3*.so files from NS3_BUILD_DIR.
# -------------------------------------------------------------------------
set(_ns3_link_list "")

if(TARGET uav::ns3)
  # If uav::ns3 (alias to ns3::ns3) exists, use it — CMake will expand its transitive link deps.
  list(APPEND _ns3_link_list uav::ns3)
elseif(TARGET ns3::ns3)
  list(APPEND _ns3_link_list ns3::ns3)
else()
  if(DEFINED NS3_BUILD_DIR AND IS_DIRECTORY "${NS3_BUILD_DIR}/lib")
    message(STATUS "Building explicit ns-3 .so link list from ${NS3_BUILD_DIR}/lib")

    # helper macro: append lib if exists
    macro(_append_ns3_lib_if_exists libname)
      if(EXISTS "${NS3_BUILD_DIR}/lib/${libname}")
        list(APPEND _ns3_link_list "${NS3_BUILD_DIR}/lib/${libname}")
      endif()
    endmacro()

    # Append in an order that usually ensures dependencies are available:
    # core -> network -> internet -> internet-apps -> applications -> mobility -> wifi -> point-to-point -> propagation -> energy -> aodv -> others...
    _append_ns3_lib_if_exists("libns3.46-core-default.so")
    _append_ns3_lib_if_exists("libns3.46-network-default.so")
    _append_ns3_lib_if_exists("libns3.46-internet-default.so")
    _append_ns3_lib_if_exists("libns3.46-internet-apps-default.so")
    _append_ns3_lib_if_exists("libns3.46-applications-default.so")
    _append_ns3_lib_if_exists("libns3.46-mobility-default.so")
    _append_ns3_lib_if_exists("libns3.46-wifi-default.so")
    _append_ns3_lib_if_exists("libns3.46-point-to-point-default.so")
    _append_ns3_lib_if_exists("libns3.46-propagation-default.so")
    _append_ns3_lib_if_exists("libns3.46-energy-default.so")
    _append_ns3_lib_if_exists("libns3.46-aodv-default.so")
    # also include remaining commonly-needed modules if present
    _append_ns3_lib_if_exists("libns3.46-network-test-default.so")
    _append_ns3_lib_if_exists("libns3.46-core-test-default.so")
    message(STATUS "ns-3 link list: ${_ns3_link_list}")
  else()
    message(WARNING "NS3_BUILD_DIR not set or ${NS3_BUILD_DIR}/lib missing; cannot auto-discover ns-3 .so files.")
  endif()
endif()

# -------------------------------------------------------------------------
# Other project modules / extra libs to link (metrics, aodv ext, crypto, auth, extras)
# We'll gather these and append them between energy and ns-3 libs.
# -------------------------------------------------------------------------
set(_other_uav_libs "")

if(TARGET uav_metrics)
  list(APPEND _other_uav_libs uav::metrics)
elseif(EXISTS "${CMAKE_BINARY_DIR}/lib/libuav_metrics.a")
  list(APPEND _other_uav_libs "${CMAKE_BINARY_DIR}/lib/libuav_metrics.a")
endif()

if(TARGET uav_aodv_ext)
  list(APPEND _other_uav_libs uav_aodv_ext)
elseif(EXISTS "${CMAKE_BINARY_DIR}/lib/libuav_aodv_ext.a")
  list(APPEND _other_uav_libs "${CMAKE_BINARY_DIR}/lib/libuav_aodv_ext.a")
endif()

if(TARGET crypto_backends)
  list(APPEND _other_uav_libs crypto_backends)
elseif(EXISTS "${CMAKE_BINARY_DIR}/lib/libcrypto_backends.a")
  list(APPEND _other_uav_libs "${CMAKE_BINARY_DIR}/lib/libcrypto_backends.a")
endif()

if(TARGET auth_protocol)
  list(APPEND _other_uav_libs auth_protocol)
elseif(EXISTS "${CMAKE_BINARY_DIR}/lib/libauth_protocol.a")
  list(APPEND _other_uav_libs "${CMAKE_BINARY_DIR}/lib/libauth_protocol.a")
endif()

# include any extra system libraries discovered earlier (libsodium/OpenSSL)
if(TARGET uav::extra)
  list(APPEND _other_uav_libs uav::extra)
elseif(DEFINED UAV_EXTRA_LINK_LIBS AND UAV_EXTRA_LINK_LIBS)
  list(APPEND _other_uav_libs ${UAV_EXTRA_LINK_LIBS})
endif()

# -------------------------------------------------------------------------
# Now apply link libraries in the explicit order:
#   1) energy (static archive or target)
#   2) other project libs (metrics, aodv, crypto, auth, extra)
#   3) ns-3 libs (imported target or explicit .so list)
# -------------------------------------------------------------------------
target_link_libraries(scenario_auth_to_bs
  PRIVATE
    ${_energy_link}
    ${_other_uav_libs}
    ${_ns3_link_list}
)

target_link_libraries(scenario_p2p_encrypted
  PRIVATE
    ${_energy_link}
    ${_other_uav_libs}
    ${_ns3_link_list}
)

# -------------------------------------------------------------------------
# pkg-config fallback for libsodium (redundant if uav::extra handled it)
# -------------------------------------------------------------------------
find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(LIBSODIUM libsodium QUIET)
    if(LIBSODIUM_FOUND)
        target_include_directories(scenario_auth_to_bs PRIVATE ${LIBSODIUM_INCLUDE_DIRS})
        target_link_libraries(scenario_auth_to_bs PRIVATE ${LIBSODIUM_LIBRARIES})
        target_include_directories(scenario_p2p_encrypted PRIVATE ${LIBSODIUM_INCLUDE_DIRS})
        target_link_libraries(scenario_p2p_encrypted PRIVATE ${LIBSODIUM_LIBRARIES})
    endif()
endif()

# -------------------------------------------------------------------------
# Ensure runtime loader can find ns-3 .so files without LD_LIBRARY_PATH
# -------------------------------------------------------------------------
if(DEFINED NS3_BUILD_DIR AND NS3_BUILD_DIR)
  set_target_properties(scenario_auth_to_bs PROPERTIES
    BUILD_RPATH "${NS3_BUILD_DIR}/lib"
    INSTALL_RPATH "${NS3_BUILD_DIR}/lib"
  )
  set_target_properties(scenario_p2p_encrypted PROPERTIES
    BUILD_RPATH "${NS3_BUILD_DIR}/lib"
    INSTALL_RPATH "${NS3_BUILD_DIR}/lib"
  )
endif()

# -------------------------------------------------------------------------
# Install rules
# -------------------------------------------------------------------------
install(TARGETS scenario_auth_to_bs scenario_p2p_encrypted
    RUNTIME DESTINATION bin
)

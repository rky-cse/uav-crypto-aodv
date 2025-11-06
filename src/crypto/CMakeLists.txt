# src/crypto/CMakeLists.txt
# Builds the crypto backend module with pluggable backends (libsodium, OpenSSL)
# Produces a static library "crypto_backends" to be linked with the ns-3 simulation.

cmake_minimum_required(VERSION 3.10)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources: only compile implementation files (.cc)
set(CRYPTO_SRCS
    backend_libsodium.cc
    backend_openssl.cc
)

# Public headers to install / expose
set(CRYPTO_HDRS
    ICryptoBackend.h
    backend_libsodium.h
    backend_openssl.h
)

# Create static library
add_library(crypto_backends STATIC ${CRYPTO_SRCS})

# Public include dirs (headers next to sources)
target_include_directories(crypto_backends
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Provide compile-time feature toggles depending on availability
set(_crypto_definitions "")

# Try detect libsodium (only if top-level requested)
if(DEFINED WITH_LIBSODIUM AND WITH_LIBSODIUM)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(_PKG_LIBSODIUM libsodium QUIET)
    if(_PKG_LIBSODIUM_FOUND)
      message(STATUS "crypto: libsodium found via pkg-config: ${_PKG_LIBSODIUM_VERSION}")
      target_include_directories(crypto_backends PUBLIC ${_PKG_LIBSODIUM_INCLUDE_DIRS})
      target_link_libraries(crypto_backends PUBLIC ${_PKG_LIBSODIUM_LIBRARIES})
      list(APPEND _crypto_definitions USE_LIBSODIUM)
    else()
      # try to honor top-level UAV_LIBSODIUM_* if provided by top-level cmake
      if(DEFINED UAV_LIBSODIUM_LIBS AND UAV_LIBSODIUM_LIBS)
        message(STATUS "crypto: libsodium not found via pkg-config, using UAV_LIBSODIUM_LIBS from top-level")
        if(DEFINED UAV_LIBSODIUM_INCLUDE_DIRS)
          target_include_directories(crypto_backends PUBLIC ${UAV_LIBSODIUM_INCLUDE_DIRS})
        endif()
        target_link_libraries(crypto_backends PUBLIC ${UAV_LIBSODIUM_LIBS})
        list(APPEND _crypto_definitions USE_LIBSODIUM)
      else()
        message(WARNING "crypto: libsodium requested (WITH_LIBSODIUM=ON) but not found; libsodium backend will not be built.")
      endif()
    endif()
  else()
    message(WARNING "crypto: pkg-config not found; skipping libsodium detection.")
  endif()
endif()

# Try detect OpenSSL (only if top-level requested)
if(DEFINED WITH_OPENSSL AND WITH_OPENSSL)
  find_package(OpenSSL QUIET)
  if(OpenSSL_FOUND)
    message(STATUS "crypto: OpenSSL found: ${OpenSSL_VERSION}")
    target_include_directories(crypto_backends PUBLIC ${OPENSSL_INCLUDE_DIR})
    target_link_libraries(crypto_backends PUBLIC OpenSSL::Crypto OpenSSL::SSL)
    list(APPEND _crypto_definitions USE_OPENSSL)
  else()
    message(WARNING "crypto: OpenSSL requested (WITH_OPENSSL=ON) but not found; OpenSSL backend will not be built.")
  endif()
endif()

# Link any extra global libs discovered by top-level (e.g., libsodium/OpenSSL list)
if(DEFINED _EXTRA_LINK_LIBS AND _EXTRA_LINK_LIBS)
  target_link_libraries(crypto_backends PUBLIC ${_EXTRA_LINK_LIBS})
endif()

# Add compile definitions for enabled backends
if(_crypto_definitions)
  foreach(_def IN LISTS _crypto_definitions)
    # define as -D<DEF>
    target_compile_definitions(crypto_backends PRIVATE ${_def})
  endforeach()
endif()

# If no backend was enabled/available, warn the user (but still build library — it may be empty)
if(NOT (TARGET crypto_backends))
  # should not happen because we created the target; keep check for safety
  message(FATAL_ERROR "crypto: failed to create crypto_backends target")
endif()

# Export an alias
add_library(uav::crypto ALIAS crypto_backends)

# Installation
install(TARGETS crypto_backends
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

install(FILES ${CRYPTO_HDRS}
    DESTINATION include/uav/crypto
)

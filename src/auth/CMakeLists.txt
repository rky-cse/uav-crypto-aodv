# src/auth/CMakeLists.txt
# Build the auth protocol module which depends on the crypto backend library.

cmake_minimum_required(VERSION 3.10)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources (compile units only)
set(AUTH_SRCS
    auth_protocol.cc
)

# Public headers
set(AUTH_HDRS
    auth_protocol.h
)

# Create static library target
add_library(auth_protocol STATIC ${AUTH_SRCS})

# Public include directories — allow consumers to include "auth/auth_protocol.h"
target_include_directories(auth_protocol
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include/uav/auth>
)

# If the top-level Findns3 exported NS3_INCLUDE_DIRS is present, add it as an interface include
# (safe — variable may be empty)
if(DEFINED NS3_INCLUDE_DIRS AND NS3_INCLUDE_DIRS)
  target_include_directories(auth_protocol PUBLIC ${NS3_INCLUDE_DIRS})
endif()

# Link against the crypto backend library if available.
# Prefer the target crypto_backends if present (created by src/crypto/CMakeLists.txt)
if(TARGET crypto_backends)
  target_link_libraries(auth_protocol
    PUBLIC
      crypto_backends
  )
else()
  message(WARNING "auth_protocol: crypto_backends target not found. The auth module will build, but crypto features will be unresolved at link time until crypto_backends is available.")
endif()

# Optionally expose an alias for consumers inside this superproject
add_library(uav::auth ALIAS auth_protocol)

# Installation
install(TARGETS auth_protocol
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

# Install headers under include/uav/auth for a clear namespace layout
install(FILES ${AUTH_HDRS} DESTINATION include/uav/auth)

# One independently linkable adapter. Only the test executable sees the WSL fake.
option(CONTROLLER_BUILD_IPCS "Build the board IPCS transport against the BSP UIO SDK" OFF)
set(INSTANCE "1" CACHE STRING "C1 IPCS instance for all command and feedback frames")
set(CHANNEL "1" CACHE STRING "Managed IPCS channel for all command and feedback frames")
if(NOT INSTANCE MATCHES "^[0-9]$" OR NOT CHANNEL MATCHES "^[0-9]$")
  message(FATAL_ERROR "INSTANCE and CHANNEL must be single decimal indices")
endif()

set(transport_sources src/ipcs_transport.cpp config/output/src/ipcs_Ip_Cfg.c)

function(configure_transport target driver_include)
  target_include_directories(${target}
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE config/output/include "${driver_include}" stub_test/compat)
  target_compile_definitions(${target} PRIVATE INSTANCE=${INSTANCE} CHANNEL=${CHANNEL})
  set_target_properties(${target} PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
    C_STANDARD 11 C_STANDARD_REQUIRED YES)
  target_compile_options(${target} PRIVATE -Wall -Wextra)
endfunction()

if(CONTROLLER_BUILD_IPCS)
  find_path(IPCS_INCLUDE_DIR ipc-shm.h PATH_SUFFIXES ipc-shm)
  find_library(IPCS_UIO_LIBRARY NAMES ipc-shm)
  if(NOT EXISTS "${IPCS_INCLUDE_DIR}/ipc-shm.h" OR NOT EXISTS "${IPCS_UIO_LIBRARY}")
    message(FATAL_ERROR "IPCS requires the BSP user-space header and library; set IPCS_INCLUDE_DIR and IPCS_UIO_LIBRARY")
  endif()
  # Reuse the same adapter in the standalone library and the offline node.
  # The single-file node must not require a separate adapter .so at runtime.
  add_library(controller_ipcs_objects OBJECT ${transport_sources})
  configure_transport(controller_ipcs_objects "${IPCS_INCLUDE_DIR}")
  set_target_properties(controller_ipcs_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_definitions(controller_ipcs_objects PRIVATE R680A_SINGLE_USE_UIO)
  target_link_libraries(controller_ipcs_objects PUBLIC "${IPCS_UIO_LIBRARY}" Threads::Threads rt)
  add_library(controller_ipcs SHARED)
  target_link_libraries(controller_ipcs PUBLIC controller_ipcs_objects)
  set_target_properties(controller_ipcs PROPERTIES VERSION 1.0.0 SOVERSION 1 LINK_FLAGS "-Wl,--no-undefined")
  install(TARGETS controller_ipcs LIBRARY DESTINATION lib)
  install(DIRECTORY ../include/ include/ DESTINATION include
    PATTERN "simulated_transport.hpp" EXCLUDE)
endif()

# The stub tree is a sibling of controller_ws in the full checkout only.
get_filename_component(stub_include
  "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../src/ipcs_new_stub/ipcs_cores/mpu" ABSOLUTE)
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING AND EXISTS "${stub_include}/ipc-shm.h")
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_ipcs_transport test/test_ipcs_transport.cpp ${transport_sources} TIMEOUT 30)
  if(TARGET test_ipcs_transport)
    configure_transport(test_ipcs_transport "${stub_include}")
  endif()
endif()

add_library(southbound_interface INTERFACE)
target_include_directories(southbound_interface INTERFACE include)
add_subdirectory(ipcs)

if(NOT CONTROLLER_BUILD_IPCS OR BUILD_TESTING)
  add_library(simulated_transport STATIC src/simulated_transport.cpp)
  target_link_libraries(simulated_transport PUBLIC southbound_interface Threads::Threads)
  set_target_properties(simulated_transport PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
endif()

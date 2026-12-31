add_library(northbound_transport STATIC src/controller_gateway.cpp src/run.cpp)
target_compile_features(northbound_transport PUBLIC cxx_std_17)
target_include_directories(northbound_transport PUBLIC include)
target_link_libraries(northbound_transport southbound_interface Threads::Threads)
ament_target_dependencies(northbound_transport rclcpp std_msgs)

if(NOT CONTROLLER_BUILD_IPCS OR BUILD_TESTING)
  add_library(simulated_transport STATIC test/support/simulated_transport.cpp)
  target_include_directories(simulated_transport PUBLIC test/support include)
  target_link_libraries(simulated_transport PUBLIC southbound_interface Threads::Threads)
  set_target_properties(simulated_transport PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
endif()

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_frame_codec test/test_frame_codec.cpp)
  target_link_libraries(test_frame_codec simulated_transport)
  ament_add_gtest(test_controller_gateway test/test_controller_gateway.cpp TIMEOUT 30
    ENV "ROS_LOCALHOST_ONLY=1")
  target_link_libraries(test_controller_gateway northbound_transport simulated_transport)
endif()

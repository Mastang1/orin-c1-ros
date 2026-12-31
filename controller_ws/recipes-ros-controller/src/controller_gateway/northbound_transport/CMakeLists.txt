add_library(frame_codec STATIC src/frame_codec.cpp)
target_compile_features(frame_codec PUBLIC cxx_std_17)
target_include_directories(frame_codec PUBLIC include)

add_library(northbound_transport STATIC src/run.cpp src/controller_gateway.cpp)
target_link_libraries(northbound_transport frame_codec)
ament_target_dependencies(northbound_transport rclcpp rcl_interfaces std_msgs)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_frame_codec test/test_frame_codec.cpp)
  target_link_libraries(test_frame_codec frame_codec)
  ament_add_gtest(test_controller_gateway test/test_controller_gateway.cpp TIMEOUT 30
    ENV "ROS_LOCALHOST_ONLY=1")
  target_link_libraries(test_controller_gateway northbound_transport)
endif()

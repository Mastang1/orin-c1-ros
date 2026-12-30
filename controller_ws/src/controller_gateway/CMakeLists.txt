cmake_minimum_required(VERSION 3.8)
project(controller_gateway)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rcl_interfaces REQUIRED)
find_package(std_msgs REQUIRED)

add_library(frame_codec STATIC src/frame_codec.cpp)
target_compile_features(frame_codec PUBLIC cxx_std_17)
target_include_directories(frame_codec PUBLIC include)

add_library(controller_gateway STATIC src/controller_gateway.cpp)
target_link_libraries(controller_gateway frame_codec)
ament_target_dependencies(controller_gateway rclcpp rcl_interfaces std_msgs)

add_executable(controller_gateway_node src/main.cpp)
target_link_libraries(controller_gateway_node controller_gateway)
install(TARGETS controller_gateway_node DESTINATION lib/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_frame_codec test/test_frame_codec.cpp)
  target_link_libraries(test_frame_codec frame_codec)
  ament_add_gtest(test_controller_gateway test/test_controller_gateway.cpp TIMEOUT 30
    ENV "ROS_LOCALHOST_ONLY=1")
  target_link_libraries(test_controller_gateway controller_gateway)
endif()

ament_package()

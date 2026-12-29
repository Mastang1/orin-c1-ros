cmake_minimum_required(VERSION 3.8)
project(r680a_frame_board)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rcl_interfaces REQUIRED)
find_package(std_msgs REQUIRED)

add_library(frame_codec STATIC src/frame_codec.cpp)
target_compile_features(frame_codec PUBLIC cxx_std_17)
target_include_directories(frame_codec PUBLIC include)

add_library(frame_board STATIC src/frame_board.cpp)
target_link_libraries(frame_board frame_codec)
ament_target_dependencies(frame_board rclcpp rcl_interfaces std_msgs)

add_executable(frame_board_node src/main.cpp)
target_link_libraries(frame_board_node frame_board)
install(TARGETS frame_board_node DESTINATION lib/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_frame_codec test/test_frame_codec.cpp)
  target_link_libraries(test_frame_codec frame_codec)
  ament_add_gtest(test_frame_board test/test_frame_board.cpp TIMEOUT 30
    ENV "ROS_LOCALHOST_ONLY=1")
  target_link_libraries(test_frame_board frame_board)
endif()

ament_package()

cmake_minimum_required(VERSION 3.8)
project(controller_gateway)

find_package(ament_cmake REQUIRED)
# Imported ROS targets must be visible when linking the executable here.
find_package(rclcpp REQUIRED)
find_package(rcl_interfaces REQUIRED)
find_package(std_msgs REQUIRED)

add_subdirectory(northbound_transport)
add_subdirectory(southbound_transport/ipcs)

add_executable(controller_gateway_node main.cpp)
target_link_libraries(controller_gateway_node PRIVATE northbound_transport)
install(TARGETS controller_gateway_node DESTINATION lib/${PROJECT_NAME})

ament_package()

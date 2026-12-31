cmake_minimum_required(VERSION 3.12)
project(controller_gateway)

find_package(ament_cmake REQUIRED)
# Imported ROS targets must be visible when linking the executable here.
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)

find_package(Threads REQUIRED)
add_subdirectory(southbound_transport)
add_subdirectory(northbound_transport)

add_executable(controller_gateway_node main.cpp northbound_transport/src/run.cpp)
target_include_directories(controller_gateway_node PRIVATE southbound_transport/src)
target_link_libraries(controller_gateway_node PRIVATE northbound_transport)
if(CONTROLLER_BUILD_IPCS)
  target_compile_definitions(controller_gateway_node PRIVATE CONTROLLER_BUILD_IPCS)
  target_link_libraries(controller_gateway_node PRIVATE controller_ipcs_objects)
else()
  target_link_libraries(controller_gateway_node PRIVATE simulated_transport)
endif()
install(TARGETS controller_gateway_node DESTINATION lib/${PROJECT_NAME})

ament_package()

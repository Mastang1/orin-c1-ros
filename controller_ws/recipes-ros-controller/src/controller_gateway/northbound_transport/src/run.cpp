#include "controller_gateway/run.hpp"

#include "controller_gateway/controller_gateway.hpp"
#include "transport_factory.hpp"

#include <exception>
#include <iostream>
#include <memory>

int controller::northbound::run(int argc, char ** argv)
{
  try {
    rclcpp::init(argc, argv);
    auto gateway = std::make_shared<controller::ControllerGateway>(
      controller::southbound::make_transport());
    rclcpp::spin(gateway);
    gateway->stop();
    if (rclcpp::ok()) {
      rclcpp::shutdown();
    }
    return 0;
  } catch (const std::exception & e) {
    std::cerr << "controller_gateway_node: " << e.what() << std::endl;
    if (rclcpp::ok()) {
      rclcpp::shutdown();
    }
    return 1;
  }
}

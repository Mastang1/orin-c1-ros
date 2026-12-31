#include "controller_gateway/run.hpp"

#include "controller_gateway/controller_gateway.hpp"

#include <exception>
#include <iostream>
#include <memory>

int controller::northbound::run(int argc, char ** argv, TransportFactory make_transport)
{
  try {
    rclcpp::init(argc, argv);
    auto gateway = std::make_shared<controller::ControllerGateway>(make_transport());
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

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/u_int8_multi_array.hpp>

#include "controller_gateway/southbound_transport.hpp"

namespace controller {

class ControllerGateway final : public rclcpp::Node {
public:
  explicit ControllerGateway(
    std::shared_ptr<southbound::ISouthboundTransport> transport,
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions());
  ~ControllerGateway() override;
  void stop();

private:
  using Frame = std_msgs::msg::UInt8MultiArray;
  enum class Route { forward, local };

  static Route filter(std::uint8_t header);
  void on_command(Frame::ConstSharedPtr message);
  void receive_feedback();

  std::shared_ptr<southbound::ISouthboundTransport> transport_;
  rclcpp::Subscription<Frame>::SharedPtr commands_;
  rclcpp::Publisher<Frame>::SharedPtr feedback_;
  std::atomic<bool> stopping_{false};
  std::thread receiver_;
};

}  // namespace controller

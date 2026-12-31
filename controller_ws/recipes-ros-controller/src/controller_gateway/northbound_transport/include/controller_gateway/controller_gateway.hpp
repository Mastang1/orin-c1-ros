#pragma once

#include <chrono>
#include <cstdint>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/u_int8_multi_array.hpp>

#include "controller_gateway/frame_codec.hpp"

namespace controller {

class ControllerGateway final : public rclcpp::Node {
public:
  explicit ControllerGateway(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());
  void stop();

private:
  using Frame = std_msgs::msg::UInt8MultiArray;
  using Clock = std::chrono::steady_clock;

  void on_command(Frame::ConstSharedPtr message);
  void on_feedback_timer();

  Velocity velocity_{};
  std::uint64_t received_ = 0;
  std::uint64_t sent_ = 0;
  std::size_t command_sources_ = 0;
  std::chrono::nanoseconds period_{};
  Clock::time_point last_tick_{};
  rclcpp::Subscription<Frame>::SharedPtr commands_;
  rclcpp::Publisher<Frame>::SharedPtr feedback_;
  rclcpp::TimerBase::SharedPtr timer_;
};

}  // namespace controller

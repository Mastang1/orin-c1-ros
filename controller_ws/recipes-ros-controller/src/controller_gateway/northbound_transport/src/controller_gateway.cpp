#include "controller_gateway/controller_gateway.hpp"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include <rcl_interfaces/msg/parameter_descriptor.hpp>

namespace controller {
namespace {

std::string topic(const char * key, const char * fallback)
{
  const char * value = std::getenv(key);
  if (!value) {
    return fallback;
  }
  if (value[0] != '/') {
    throw std::invalid_argument(std::string(key) + " must be an absolute topic");
  }
  return value;
}

std::chrono::nanoseconds period_from_hz(double hz)
{
  if (!(hz > 0.0) || !std::isfinite(hz)) {
    throw std::invalid_argument("feedback_hz must be finite and positive");
  }
  const long double ns = 1.0e9L / hz;
  if (ns < 1 || ns >= std::chrono::nanoseconds::max().count()) {
    throw std::invalid_argument("feedback_hz cannot be represented as a timer period");
  }
  return std::chrono::nanoseconds(static_cast<std::int64_t>(ns));
}

// Use stdout instead of a size-limited log entry. Never truncate malformed input.
void print_frame(const char * direction, std::uint64_t id, const Bytes & data)
{
  std::ostringstream line;
  line << direction << " id=" << id << " len=" << data.size() << " hex="
       << std::uppercase << std::hex << std::setfill('0');
  for (std::size_t i = 0; i < data.size(); ++i) {
    if (i) {
      line << ' ';
    }
    line << std::setw(2) << static_cast<unsigned>(data[i]);
  }
  std::cout << line.str() << std::endl;
  if (!std::cout) {
    throw std::runtime_error("frame output failed");
  }
}

void log_result(std::uint64_t id, const Command & command, const Bytes & data)
{
  std::ostringstream line;
  line << "RX id=" << id << " kind=";
  switch (command.kind) {
    case Kind::invalid:
      line << "invalid status=REJECTED reason=" << command.error;
      break;
    case Kind::velocity: {
      const auto & v = command.velocity;
      line << "velocity status=RECEIVED vx_raw=" << v.x
           << " vy_raw=" << v.y << " wz_raw=" << v.yaw;
      if (v.x == 0 && v.y == 0 && v.yaw == 0 && data[1] == 0) {
        line << " equivalent=zero_velocity_or_status";
      }
      break;
    }
    case Kind::arm:
      line << "arm status=RECEIVED extra=" << std::uppercase << std::hex
           << std::setfill('0') << std::setw(2) << static_cast<unsigned>(data[10]);
      break;
    case Kind::security:
      line << "security status=RECEIVED enabled=" << (data[2] == 0xB1);
      break;
    case Kind::recharge:
      line << "recharge status=RECEIVED enabled=" << (data[2] == 0xA1);
      break;
    case Kind::rgb:
      line << "rgb status=RECEIVED";
      break;
    case Kind::lift:
      line << "lift status=RECEIVED";
      break;
  }
  std::cout << line.str() << std::endl;
}

}  // namespace

ControllerGateway::ControllerGateway(const rclcpp::NodeOptions & options)
: Node("controller_gateway", options)
{
  rcl_interfaces::msg::ParameterDescriptor descriptor;
  descriptor.read_only = true;
  const double hz = declare_parameter<double>("feedback_hz", 50.0, descriptor);
  period_ = period_from_hz(hz);

  const auto topics = get_node_topics_interface();
  const auto command_topic = topic("R680A_FRAME_TX", "/controller/in/command_frame");
  const auto feedback_topic = topic("R680A_FRAME_RX", "/controller/out/feedback_frame");
  if (command_topic == feedback_topic ||
      topics->resolve_topic_name(command_topic) == topics->resolve_topic_name(feedback_topic)) {
    throw std::invalid_argument("command and feedback topics must be distinct");
  }

  const auto qos = rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile();
  commands_ = create_subscription<Frame>(
    command_topic, qos, [this](Frame::ConstSharedPtr message) {on_command(message);});
  feedback_ = create_publisher<Frame>(feedback_topic, qos);
  last_tick_ = Clock::now();
  timer_ = create_wall_timer(period_, [this] {on_feedback_timer();});
  RCLCPP_INFO(get_logger(), "Simulation only. Commands %s, feedback %s at %.6g Hz",
    commands_->get_topic_name(), feedback_->get_topic_name(), hz);
}

void ControllerGateway::on_command(Frame::ConstSharedPtr message)
{
  print_frame("RX", ++received_, message->data);
  const auto & layout = message->layout;
  const auto command = (layout.dim.empty() && layout.data_offset == 0) ?
    classify_command(message->data) : Command{Kind::invalid, "layout"};
  if (command.kind == Kind::velocity) {
    velocity_ = command.velocity;
  }
  log_result(received_, command, message->data);
}

void ControllerGateway::on_feedback_timer()
{
  const auto now = Clock::now();
  const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_tick_);
  last_tick_ = now;
  if (elapsed > period_ && elapsed - period_ > period_ / 2) {
    RCLCPP_WARN(get_logger(), "Late feedback: %.3f ms since previous tick", elapsed.count() / 1e6);
  }
  const auto sources = commands_->get_publisher_count();
  if (sources != command_sources_) {
    command_sources_ = sources;
    if (sources != 1) {
      RCLCPP_WARN(get_logger(), "Expected one command publisher, matched %zu", sources);
    } else {
      RCLCPP_INFO(get_logger(), "Command publisher matched");
    }
  }

  Frame frame;
  frame.data = encode_feedback(velocity_);
  feedback_->publish(frame);
  print_frame("TX", ++sent_, frame.data);
}

void ControllerGateway::stop()
{
  if (timer_) {
    timer_->cancel();
    timer_.reset();
  }
  commands_.reset();
  feedback_.reset();
}

}  // namespace controller

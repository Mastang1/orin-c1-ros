#include "controller_gateway/controller_gateway.hpp"
#include "controller_gateway/frame_error.hpp"
#include "controller_gateway/wire.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace controller {
namespace {
using southbound::Status;
using southbound::Timeout;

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

void check_startup(const char * operation, Status status)
{
  if (status != Status::ok) {
    throw std::runtime_error(std::string(operation) + " failed, status=" +
      std::to_string(static_cast<int>(status)));
  }
}

}  // namespace

ControllerGateway::ControllerGateway(
  std::shared_ptr<southbound::ISouthboundTransport> transport,
  const rclcpp::NodeOptions & options)
: Node("controller_gateway", options), transport_(std::move(transport))
{
  if (!transport_) {
    throw std::invalid_argument("Missing southbound transport");
  }
  const auto topics = get_node_topics_interface();
  const auto command_topic = topic("R680A_FRAME_TX", "/controller/in/command_frame");
  const auto feedback_topic = topic("R680A_FRAME_RX", "/controller/out/feedback_frame");
  if (command_topic == feedback_topic ||
      topics->resolve_topic_name(command_topic) == topics->resolve_topic_name(feedback_topic)) {
    throw std::invalid_argument("command and feedback topics must be distinct");
  }

  const auto qos = rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile();
  check_startup("open", transport_->open());
  try {
    check_startup("wait_ready", transport_->wait_ready(Timeout(3000)));
    feedback_ = create_publisher<Frame>(feedback_topic, qos);
    commands_ = create_subscription<Frame>(
      command_topic, qos, [this](Frame::ConstSharedPtr message) {on_command(message);});
    receiver_ = std::thread(&ControllerGateway::receive_feedback, this);
  } catch (...) {
    transport_->stop(Timeout(3000));
    throw;
  }
}

ControllerGateway::~ControllerGateway()
{
  stop();
}

ControllerGateway::Route ControllerGateway::filter(std::uint8_t header)
{
  // 此处只对校验通过的南向报文按帧头分流。后续为需本地处理的 header
  // 增加 case，处理完返回 Route::local，避免同一帧再发给 CM7。
  switch (header) {
    default:
      return Route::forward;
  }
}

void ControllerGateway::on_command(Frame::ConstSharedPtr message)
{
  const auto & data = message->data;
  const auto kind = northbound::wire::classify_command(data.data(), data.size());
  if (!message->layout.dim.empty() || message->layout.data_offset != 0 ||
      kind == northbound::wire::CommandKind::invalid) {
    northbound::report_invalid("command", data.data(), data.size());
    return;
  }
  if (filter(data.front()) == Route::local) {
    return;
  }
  const auto result = transport_->send(data.data(), data.size());
  if (result != Status::ok) {
    RCLCPP_ERROR(get_logger(), "Southbound send failed, kind=%d status=%d",
      static_cast<int>(kind), static_cast<int>(result));
  }
}

void ControllerGateway::receive_feedback()
{
  const auto context = get_node_base_interface()->get_context();
  try {
    // Keep the complete input for diagnostics, including unexpected lengths.
    std::vector<std::uint8_t> bytes(24);
    Frame message;
    while (!stopping_ && rclcpp::ok(context)) {
      std::size_t length = 0;
      const auto result = transport_->receive(bytes.data(), bytes.size(), length, Timeout(100));
      if (stopping_ || result == Status::stopped) {
        break;
      }
      if (result == Status::timeout) {
        continue;
      }
      if (result == Status::buffer_too_small && length > bytes.size()) {
        bytes.resize(length);
        continue;  // The same message is still at the head of the queue.
      }
      if (result != Status::ok) {
        RCLCPP_ERROR(get_logger(), "Southbound receive failed, status=%d", static_cast<int>(result));
        if (result == Status::queue_full || result == Status::message_too_large) {
          continue;
        }
        break;
      }
      if (length > bytes.size()) {
        RCLCPP_ERROR(get_logger(), "Southbound returned an invalid length: %zu", length);
        break;
      }
      if (!northbound::wire::valid_feedback(bytes.data(), length)) {
        northbound::report_invalid("feedback", bytes.data(), length);
        continue;
      }
      message.data.assign(bytes.begin(), bytes.begin() + length);
      feedback_->publish(message);
    }
  } catch (const std::exception & error) {
    if (rclcpp::ok(context)) {
      RCLCPP_ERROR(get_logger(), "Feedback processing failed: %s", error.what());
    }
  }
}

void ControllerGateway::stop()
{
  if (stopping_.exchange(true)) {
    return;
  }
  // The single-threaded executor has left spin(). Wake receive before joining it.
  commands_.reset();
  const auto result = transport_->stop(Timeout(3000));
  if (receiver_.joinable()) {
    receiver_.join();
  }
  feedback_.reset();
  if (result != Status::ok) {
    RCLCPP_ERROR(get_logger(), "Southbound stop failed, status=%d", static_cast<int>(result));
  }
}

}  // namespace controller

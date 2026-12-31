#include "controller_gateway/controller_gateway.hpp"
#include "controller_gateway/frame_error.hpp"
#include "controller_gateway/wire.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>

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

ControllerGateway::Route ControllerGateway::filter(const southbound::CommandFrame & frame)
{
  // 此处只对校验通过的南向报文按帧头分流。后续为需本地处理的 header
  // 增加 case，处理完返回 Route::local，避免同一帧再发给 CM7。
  switch (frame[0]) {
    default:
      return Route::forward;
  }
}

void ControllerGateway::on_command(Frame::ConstSharedPtr message)
{
  const auto & data = message->data;
  southbound::CommandFrame frame;
  if (!message->layout.dim.empty() || message->layout.data_offset != 0 ||
      data.size() != frame.size()) {
    southbound::report_invalid("command", data.data(), data.size());
    return;
  }

  std::copy(data.begin(), data.end(), frame.begin());
  southbound::CommandKind kind;
  if (!southbound::wire::classify_command(frame, kind)) {
    southbound::report_invalid("command", data.data(), data.size());
    return;
  }
  if (filter(frame) == Route::local) {
    return;
  }
  const auto result = transport_->send(kind, frame);
  if (result != Status::ok) {
    RCLCPP_ERROR(get_logger(), "Southbound send failed, kind=%d status=%d",
      static_cast<int>(kind), static_cast<int>(result));
  }
}

void ControllerGateway::receive_feedback()
{
  const auto context = get_node_base_interface()->get_context();
  while (!stopping_ && rclcpp::ok(context)) {
    southbound::FeedbackFrame frame;
    const auto result = transport_->receive(frame, Timeout(100));
    if (stopping_ || result == Status::stopped) {
      break;
    }
    if (result == Status::timeout || result == Status::invalid_frame) {
      // IPCS reports the full invalid payload before releasing its managed buffer.
      continue;
    }
    if (result != Status::ok) {
      RCLCPP_ERROR(get_logger(), "Southbound receive failed, status=%d", static_cast<int>(result));
      if (result == Status::queue_full) {
        continue;
      }
      break;
    }
    if (!southbound::wire::valid_feedback(frame)) {
      southbound::report_invalid("feedback", frame.bytes.data(),
        std::min(frame.length, frame.bytes.size()));
      continue;
    }
    try {
      Frame message;
      message.data.assign(frame.bytes.begin(), frame.bytes.begin() + frame.length);
      feedback_->publish(message);
    } catch (const std::exception & error) {
      if (rclcpp::ok(context)) {
        RCLCPP_ERROR(get_logger(), "Feedback publish failed: %s", error.what());
      }
      break;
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

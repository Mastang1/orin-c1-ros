#include "turn_on_wheeltec_robot/ros_frame_port.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <utility>

#include <rclcpp/rclcpp.hpp>
#include <rclcpp/wait_set.hpp>
#include <std_msgs/msg/u_int8_multi_array.hpp>

namespace r680a {
namespace {
using Frame = std_msgs::msg::UInt8MultiArray;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

std::string topic_name(const char * variable, const char * fallback)
{
  const char * configured = std::getenv(variable);
  const std::string name = configured ? configured : fallback;
  if (name.empty() || name.front() != '/') {
    throw std::invalid_argument(std::string(variable) + " must be an absolute ROS topic");
  }
  return name;
}

// The default context can stop while the driver is waiting for a byte.
// Keep the transport alive until the driver's two final writes have returned.
struct ReadInterrupt {
  explicit ReadInterrupt(const rclcpp::Context::SharedPtr & context)
  : guard(std::make_shared<rclcpp::GuardCondition>(context)) {}

  std::atomic<bool> stopped{false};
  rclcpp::GuardCondition::SharedPtr guard;

  void request() noexcept
  {
    stopped.store(true);
    try {
      guard->trigger();
    } catch (...) {
      std::fputs("R680A: read interrupt failed, waiting for timeout\n", stderr);
    }
  }
};

struct Channel {
  rclcpp::Context::SharedPtr context = std::make_shared<rclcpp::Context>();
  rclcpp::Node::SharedPtr node;
  rclcpp::Publisher<Frame>::SharedPtr tx;
  rclcpp::Subscription<Frame>::SharedPtr rx;
  std::shared_ptr<ReadInterrupt> interrupt;
  std::unique_ptr<rclcpp::WaitSet> wait;
  rclcpp::OnShutdownCallbackHandle on_shutdown;
  Frame current;
  std::size_t cursor = 0;

  void start()
  {
    const auto down = topic_name("R680A_FRAME_TX", "/controller/in/command_frame");
    const auto up = topic_name("R680A_FRAME_RX", "/controller/out/feedback_frame");
    if (up == down) {
      throw std::invalid_argument("R680A_FRAME_TX and R680A_FRAME_RX must be different");
    }

    rclcpp::InitOptions init;
    init.shutdown_on_signal = false;
    init.auto_initialize_logging(false);  // The driver's default context owns logging.
    context->init(0, nullptr, init);
    rclcpp::NodeOptions options;
    options.context(context).use_global_arguments(false).use_intra_process_comms(false);
    node = std::make_shared<rclcpp::Node>("r680a_frame_port", options);
    const auto qos = rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile();
    tx = node->create_publisher<Frame>(down, qos);
    // This subscription has a single consumer, take(). No executor dispatches it.
    rx = node->create_subscription<Frame>(up, qos, [](Frame::ConstSharedPtr) {});
    interrupt = std::make_shared<ReadInterrupt>(context);
    wait.reset(new rclcpp::WaitSet({}, {}, {}, {}, {}, {}, context));
    rclcpp::SubscriptionWaitSetMask mask;
    mask.include_events = false;
    mask.include_intra_process_waitable = false;
    wait->add_subscription(rx, mask);
    wait->add_guard_condition(interrupt->guard);

    auto owner = rclcpp::contexts::get_global_default_context();
    std::weak_ptr<ReadInterrupt> weak = interrupt;
    on_shutdown = owner->add_on_shutdown_callback([weak]() noexcept {
      if (auto signal = weak.lock()) {
        signal->request();
      }
    });
    if (!owner->is_valid()) {
      interrupt->request();
    }
    RCLCPP_INFO(node->get_logger(), "ROS 2 frame port TX=%s RX=%s (no UART)",
      down.c_str(), up.c_str());
  }

  ~Channel() noexcept
  {
    try {
      rclcpp::contexts::get_global_default_context()->remove_on_shutdown_callback(on_shutdown);
    } catch (...) {
      std::fputs("R680A: unable to detach read interrupt\n", stderr);
    }
    wait.reset();
    interrupt.reset();
    rx.reset();
    tx.reset();
    node.reset();
    try {
      if (context->is_valid()) {
        context->shutdown("frame port closed");
      }
    } catch (...) {
      std::fputs("R680A: transport context shutdown failed\n", stderr);
    }
  }

  std::size_t read_byte(std::uint8_t * out, Clock::time_point deadline)
  {
    rclcpp::MessageInfo info;
    while (!interrupt->stopped.load()) {
      if (cursor < current.data.size()) {
        *out = current.data[cursor++];
        return 1;
      }
      // Never replay an exhausted buffer after a failed take or an empty sample.
      current.data.clear();
      cursor = 0;
      if (rx->take(current, info)) {
        if (!current.data.empty()) {
          continue;
        }
      } else {
        const auto remaining = deadline - Clock::now();
        if (remaining <= Clock::duration::zero()) {
          break;
        }
        const auto result = wait->wait(remaining);
        if (result.kind() != rclcpp::WaitResultKind::Ready) {
          break;
        }
      }
      if (Clock::now() >= deadline) {
        break;
      }
    }
    return 0;
  }
};
}  // namespace

struct RosFramePort::Impl {
  std::string port;
  std::uint32_t baudrate = 0;
  std::chrono::milliseconds read_timeout{2000};
  std::unique_ptr<Channel> channel;
};

RosFramePort::RosFramePort() : impl_(new Impl) {}
RosFramePort::~RosFramePort() noexcept { close(); }

void RosFramePort::setPort(const std::string & port) { impl_->port = port; }
void RosFramePort::setBaudrate(std::uint32_t baudrate) { impl_->baudrate = baudrate; }
void RosFramePort::setTimeout(serial::Timeout & timeout)
{
  impl_->read_timeout = std::chrono::milliseconds(timeout.read_timeout_constant);
}

void RosFramePort::open()
{
  if (isOpen()) {
    return;
  }
  try {
    auto channel = std::make_unique<Channel>();
    channel->start();
    impl_->channel = std::move(channel);
  } catch (const std::exception & e) {
    std::fprintf(stderr, "R680A: open failed (%s @ %u): %s\n",
      impl_->port.c_str(), impl_->baudrate, e.what());
    throw serial::IOException(__FILE__, __LINE__, e.what());
  }
}

bool RosFramePort::isOpen() const noexcept
{
  return static_cast<bool>(impl_->channel);
}

void RosFramePort::flushInput()
{
  if (!isOpen()) {
    throw serial::IOException(__FILE__, __LINE__, "frame port closed");
  }
  auto & channel = *impl_->channel;
  channel.current.data.clear();
  channel.cursor = 0;
  try {
    Frame discarded;
    rclcpp::MessageInfo info;
    const auto end = Clock::now() + 10ms;
    for (int count = 0; count < 256 && Clock::now() < end; ++count) {
      if (!channel.rx->take(discarded, info)) {
        return;
      }
    }
    std::fputs("R680A: bounded startup flush reached its limit\n", stderr);
  } catch (const std::exception & e) {
    std::fprintf(stderr, "R680A: input flush failed: %s\n", e.what());
    close();
    throw serial::IOException(__FILE__, __LINE__, e.what());
  }
}

std::size_t RosFramePort::write(const std::uint8_t * data, std::size_t n)
{
  try {
    if (!isOpen() || !data || !n) {
      throw std::invalid_argument("closed port or empty write");
    }
    Frame sample;
    sample.data.assign(data, data + n);
    impl_->channel->tx->publish(sample);
    return n;
  } catch (const std::exception & e) {
    std::fprintf(stderr, "R680A: write failed: %s\n", e.what());
    throw serial::IOException(__FILE__, __LINE__, e.what());
  }
}

std::size_t RosFramePort::read(std::uint8_t * data, std::size_t n)
{
  const auto deadline = Clock::now() + impl_->read_timeout;
  try {
    if (isOpen() && data && n == 1) {
      return impl_->channel->read_byte(data, deadline);
    }
  } catch (const std::exception & e) {
    std::fprintf(stderr, "R680A: read failed: %s\n", e.what());
  }
  // A failed open is caught by the original constructor. Do not busy-loop.
  auto owner = rclcpp::contexts::get_global_default_context();
  const auto remaining = deadline - Clock::now();
  if (remaining > Clock::duration::zero() && owner->is_valid()) {
    owner->sleep_for(remaining);
  }
  return 0;
}

void RosFramePort::close() noexcept
{
  if (!isOpen()) {
    return;
  }
  try {
    const auto & tx = impl_->channel->tx;
    if (!tx->get_subscription_count()) {
      std::fputs("R680A: no matched receiver at shutdown\n", stderr);
    } else if (!tx->wait_for_all_acked(4s)) {  // Fast DDS inter-process ACKs took up to ~3 s.
      std::fputs("R680A: timed out waiting for DDS acknowledgments\n", stderr);
    }
  } catch (...) {
    std::fputs("R680A: DDS acknowledgment unavailable\n", stderr);
  }
  impl_->channel.reset();
}
}  // namespace r680a

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "controller_gateway/controller_gateway.hpp"

namespace controller {
namespace {
using namespace std::chrono_literals;
using Frame = std_msgs::msg::UInt8MultiArray;

class ControllerGatewayTest : public testing::Test {
protected:
  void SetUp() override
  {
    // Never attach the test publisher to the actual application channels.
    const std::string base = "/controller_test_" + std::to_string(getpid());
    tx = base + "/command";
    rx = base + "/feedback";
    ASSERT_EQ(setenv("R680A_FRAME_TX", tx.c_str(), 1), 0);
    ASSERT_EQ(setenv("R680A_FRAME_RX", rx.c_str(), 1), 0);
    rclcpp::init(0, nullptr);
  }

  void TearDown() override {rclcpp::shutdown();}
  std::string tx;
  std::string rx;
};

TEST_F(ControllerGatewayTest, RejectsInvalidRatesAndDuplicateChannels)
{
  for (double hz : {0.0, -1.0, 1.0e-20, 1.0e12}) {
    rclcpp::NodeOptions options;
    options.append_parameter_override("feedback_hz", hz);
    EXPECT_THROW(std::make_shared<ControllerGateway>(options), std::invalid_argument);
  }
  ASSERT_EQ(setenv("R680A_FRAME_RX", tx.c_str(), 1), 0);
  EXPECT_THROW(std::make_shared<ControllerGateway>(), std::invalid_argument);
}

TEST_F(ControllerGatewayTest, PublishesPeriodicStateAndAppliesCommandsInOrder)
{
  auto gateway = std::make_shared<ControllerGateway>();
  EXPECT_STREQ(gateway->get_name(), "controller_gateway");
  auto peer = std::make_shared<rclcpp::Node>("test_controller_gateway_peer");
  const auto qos = rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile();
  auto commands = peer->create_publisher<Frame>(tx, qos);
  std::vector<Bytes> frames;
  auto feedback = peer->create_subscription<Frame>(rx, qos, [&](Frame::ConstSharedPtr frame) {
      EXPECT_TRUE(frame->layout.dim.empty());
      EXPECT_EQ(frame->layout.data_offset, 0u);
      frames.push_back(frame->data);
    });

  rclcpp::executors::SingleThreadedExecutor executor;
  executor.add_node(gateway);
  executor.add_node(peer);
  auto until = [&](auto ready) {
      const auto deadline = std::chrono::steady_clock::now() + 3s;
      while (!ready() && std::chrono::steady_clock::now() < deadline) {
        executor.spin_once(50ms);
      }
      return ready();
    };
  ASSERT_TRUE(until([&] {return frames.size() >= 3 && commands->get_subscription_count() == 1;}));
  EXPECT_EQ(frames.back(), encode_feedback({}));

  auto send = [&](Bytes data, unsigned offset = 0) {
      Frame command;
      command.layout.data_offset = offset;
      command.data = std::move(data);
      commands->publish(command);
    };
  const Bytes forward{0x7B,0,0,0,0xFA,0,0,0,0,0x81,0x7D};
  const Bytes stop{0x7B,0,0,0,0,0,0,0,0,0x7B,0x7D};
  const auto moving = encode_feedback({250, 0, 0});
  send(stop);
  send(forward);
  ASSERT_TRUE(until([&] {return frames.back() == moving;}));
  const auto count = frames.size();
  send(stop, 1);
  send({0xAA,1,0xF4,0,0,0,0,0,0x5F,0xBB,0});
  send({0x7B,0,0,0,0,0,0,0,0,0,0x7D});
  ASSERT_TRUE(until([&] {return frames.size() >= count + 4;}));
  EXPECT_EQ(frames.back(), moving);
  send(forward);
  send(stop);
  ASSERT_TRUE(until([&] {return frames.back() == encode_feedback({});}));
  gateway->stop();
  gateway->stop();
  ASSERT_TRUE(until([&] {return feedback->get_publisher_count() == 0;}));
}

}  // namespace
}  // namespace controller

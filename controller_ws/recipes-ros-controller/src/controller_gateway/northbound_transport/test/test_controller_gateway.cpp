#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <unistd.h>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/u_int8_multi_array.hpp>

#include "controller_gateway/controller_gateway.hpp"
#include "controller_gateway/simulated_transport.hpp"

namespace controller {
namespace {
using namespace std::chrono_literals;
using southbound::CommandFrame;
using southbound::CommandKind;
using southbound::FeedbackFrame;
using southbound::SimulatedTransport;
using southbound::Status;
using southbound::Timeout;
using Frame = std_msgs::msg::UInt8MultiArray;
using Payload = std::vector<std::uint8_t>;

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

TEST_F(ControllerGatewayTest, RejectsDuplicateChannels)
{
  ASSERT_EQ(setenv("R680A_FRAME_RX", tx.c_str(), 1), 0);
  EXPECT_THROW(
    std::make_shared<ControllerGateway>(std::make_shared<SimulatedTransport>()),
    std::invalid_argument);
}

class FailedStartup final : public southbound::ISouthboundTransport {
public:
  explicit FailedStartup(Status result) : result_(result) {}
  Status open() noexcept override {return result_;}
  Status wait_ready(Timeout) noexcept override {return Status::timeout;}
  Status send(CommandKind, const CommandFrame &) noexcept override {return Status::invalid_state;}
  Status receive(FeedbackFrame &, Timeout) noexcept override {return Status::invalid_state;}
  Status stop(Timeout) noexcept override {return Status::ok;}

private:
  Status result_;
};

TEST_F(ControllerGatewayTest, RejectsFailedOpenOrUnreadyTransport)
{
  for (const auto result : {Status::io_error, Status::ok}) {
    auto transport = std::make_shared<FailedStartup>(result);
    EXPECT_THROW(std::make_shared<ControllerGateway>(transport), std::runtime_error);
  }
}

TEST_F(ControllerGatewayTest, ForwardsOnlyValidFramesInOrderAndStaysSilentDuringGaps)
{
  auto transport = std::make_shared<SimulatedTransport>();
  auto gateway = std::make_shared<ControllerGateway>(transport);
  EXPECT_STREQ(gateway->get_name(), "controller_gateway");
  auto peer = std::make_shared<rclcpp::Node>("test_controller_gateway_peer");
  const auto qos = rclcpp::QoS(rclcpp::KeepAll()).reliable().durability_volatile();
  auto commands = peer->create_publisher<Frame>(tx, qos);
  std::vector<Payload> frames;
  auto feedback = peer->create_subscription<Frame>(rx, qos, [&](Frame::ConstSharedPtr frame) {
      EXPECT_TRUE(frame->layout.dim.empty());
      EXPECT_EQ(frame->layout.data_offset, 0u);
      frames.push_back(frame->data);
    });

  rclcpp::executors::SingleThreadedExecutor executor;
  executor.add_node(gateway);
  executor.add_node(peer);
  auto until = [&](auto ready, std::chrono::milliseconds budget = 3s) {
      const auto deadline = std::chrono::steady_clock::now() + budget;
      while (!ready() && std::chrono::steady_clock::now() < deadline) {
        executor.spin_once(10ms);
      }
      return ready();
    };
  ASSERT_TRUE(until([&] {
      return commands->get_subscription_count() == 1 && feedback->get_publisher_count() == 1;
    }));
  EXPECT_FALSE(until([&] {return !frames.empty();}, 100ms));

  using Write = std::pair<CommandKind, Payload>;
  const Payload park{0x7B,0,0,0,0,0,0,0,0,0x7B,0x7D};
  const std::vector<Write> expected{
    {CommandKind::velocity, {0x7B,0,0,0,0xFA,0,0,0,0,0x81,0x7D}},
    {CommandKind::arm, {0xAA,1,0xF4,0,0,0,0,0,0x5F,0xBB,0xA5}},
    {CommandKind::rgb, {0x7B,4,1,10,20,30,0,0,0,0x7E,0x7D}},
    {CommandKind::lift, {0x7B,5,0,1,0x2C,0,0,0,0,0x53,0x7D}},
    {CommandKind::security, {0x7B,0,0xB1,0,0,0,0,0,0,0xCA,0}},
    {CommandKind::velocity, {0x7B,0,1,0,0,0,0,0,0,0x7A,0x7D}},
    {CommandKind::recharge, {0x7B,1,0xA0,0,0,0,0,0,0,0xDA,0x7D}},
    {CommandKind::velocity, park},
    {CommandKind::velocity, park},
    {CommandKind::arm, {0xAA,0,0,6,0x22,1,0x87,0,8,0xBB,0x7D}}
  };
  const std::vector<Payload> reports{
    {0x7B,0,0,0xC8,0,0,0,0,0,0,0,0,0x40,0,0,0,0,0,0,0,0x5D,0xC0,0x6E,0x7D},
    {0xFA,1,0xF4,3,0xE8,5,0xDC,7,0xD0,9,0xC4,0x0B,0xB8,0,0,0,0,0x94,0xFC},
    {0x7C,5,0xDC,4,1,1,0xA1,0x7F}
  };
  auto send = [&](const Payload & data, unsigned offset = 0) {
      Frame command;
      command.layout.data_offset = offset;
      command.data = data;
      commands->publish(command);
    };
  auto inject = [&](const Payload & data) {
      FeedbackFrame frame;
      frame.bytes.fill(0xEE);  // Only the declared length may reach ROS.
      frame.length = data.size();
      std::copy(data.begin(), data.end(), frame.bytes.begin());
      return transport->inject(frame);
    };

  // Follow invalid inputs with valid ones on both paths to establish processing order.
  testing::internal::CaptureStderr();
  send(park, 1);
  send({0xAA});
  send({});
  send({0xAA,1,0xF4,0,0,0,0,0,0x5F,0xBB,0xA5,0xFF});
  send({0x7B,0,0,0,0xFA,0,0,0,0,0x80,0x7D});
  for (const auto & write : expected) {
    send(write.second);
  }
  const bool bad_injected = inject({0x7C,5,0xDC,4,1,1,0xA0,0x7F});
  bool injected = true;
  for (const auto & report : reports) {
    injected = inject(report) && injected;
  }

  std::vector<Write> sent;
  auto collect = [&] {
      CommandKind kind;
      CommandFrame bytes;
      while (transport->take_sent(kind, bytes)) {
        sent.emplace_back(kind, Payload(bytes.begin(), bytes.end()));
      }
    };
  const bool delivered = until([&] {
      collect();
      return sent.size() >= expected.size() && frames.size() >= reports.size();
    });
  const std::string errors = testing::internal::GetCapturedStderr();
  EXPECT_TRUE(bad_injected);
  EXPECT_TRUE(injected);
  EXPECT_TRUE(delivered);
  EXPECT_NE(errors.find("len=0 hex="), std::string::npos) << errors;
  EXPECT_NE(errors.find("len=12 hex=AA 01 F4 00 00 00 00 00 5F BB A5 FF"), std::string::npos);
  EXPECT_NE(errors.find("len=11 hex=7B 00 00 00 FA 00 00 00 00 80 7D"), std::string::npos) << errors;
  EXPECT_NE(errors.find("len=8 hex=7C 05 DC 04 01 01 A0 7F"), std::string::npos) << errors;

  EXPECT_FALSE(until([&] {
      collect();
      return sent.size() > expected.size() || frames.size() > reports.size();
    }, 100ms));
  EXPECT_EQ(sent, expected);
  EXPECT_EQ(frames, reports);
  ASSERT_TRUE(inject(reports.front()));
  ASSERT_TRUE(until([&] {return frames.size() > reports.size();}));
  EXPECT_EQ(frames.back(), reports.front());

  gateway->stop();
  gateway->stop();
  EXPECT_TRUE(until([&] {
      return feedback->get_publisher_count() == 0 && commands->get_subscription_count() == 0;
    }));
}

}  // namespace
}  // namespace controller

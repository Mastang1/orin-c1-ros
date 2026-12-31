#include <gtest/gtest.h>

#include "controller_gateway/simulated_transport.hpp"
#include "controller_gateway/wire.hpp"

#include <vector>

namespace controller {
namespace {

using namespace southbound;
using Bytes = std::vector<std::uint8_t>;

bool classify(const Bytes & data, CommandKind & kind)
{
  CommandFrame frame;
  if (frame.size() != data.size()) {
    return false;
  }
  std::copy(data.begin(), data.end(), frame.begin());
  return wire::classify_command(frame, kind);
}

void expect_kind(const Bytes & data, CommandKind expected)
{
  CommandKind kind;
  ASSERT_TRUE(classify(data, kind));
  EXPECT_EQ(expected, kind);
}

Bytes with_bcc(Bytes data)
{
  data[9] = 0;
  for (std::size_t i = 0; i < 9; ++i) {
    data[9] ^= data[i];
  }
  return data;
}

TEST(FrameCodec, EncodesVendorExamples)
{
  const Bytes zero{0x7B,0,0,0,0,0,0,0,0,0,0,0,0x40,0,0,0,0,0,0,0,0x5D,0xC0,0xA6,0x7D};
  const Bytes positive{0x7B,0,0,0xFA,0,0,0,0,0,0,0,0,0x40,0,0,0,0,0,0,0,0x5D,0xC0,0x5C,0x7D};
  const Bytes yaw{0x7B,0,0,0,0,0,0xFE,0x0C,0,0,0,0,0x40,0,0,0,0,0,0,0,0x5D,0xC0,0x54,0x7D};
  SimulatedTransport peer(SimulatedTransport::Mode::chassis);
  ASSERT_EQ(Status::ok, peer.open());
  ASSERT_EQ(Status::ok, peer.wait_ready(Timeout(0)));
  auto check = [&](const Bytes & expected) {
      FeedbackFrame out;
      ASSERT_EQ(Status::ok, peer.receive(out, Timeout(200)));
      ASSERT_EQ(expected.size(), out.length);
      EXPECT_TRUE(std::equal(expected.begin(), expected.end(), out.bytes.begin()));
    };
  check(zero);
  CommandFrame frame{{0x7B,0,0,0,0xFA,0,0,0,0,0x81,0x7D}};
  ASSERT_EQ(Status::ok, peer.send(CommandKind::velocity, frame));
  check(positive);
  frame = {{0x7B,0,0,0,0,0,0,0xFE,0x0C,0x89,0x7D}};
  ASSERT_EQ(Status::ok, peer.send(CommandKind::velocity, frame));
  check(yaw);
}

TEST(FrameCodec, PreservesSignedBigEndianVelocities)
{
  auto data = with_bcc({0x7B,1,1,0x80,0,0x7F,0xFF,0xFE,0x0C,0,0x7D});
  expect_kind(data, CommandKind::velocity);
  CommandFrame frame;
  std::copy(data.begin(), data.end(), frame.begin());
  SimulatedTransport peer(SimulatedTransport::Mode::chassis);
  ASSERT_EQ(Status::ok, peer.open());
  ASSERT_EQ(Status::ok, peer.wait_ready(Timeout(0)));
  ASSERT_EQ(Status::ok, peer.send(CommandKind::velocity, frame));
  FeedbackFrame feedback;
  ASSERT_EQ(Status::ok, peer.receive(feedback, Timeout(100)));
  EXPECT_TRUE(std::equal(data.begin() + 3, data.begin() + 9, feedback.bytes.begin() + 2));
  EXPECT_TRUE(wire::valid_feedback(feedback));
  EXPECT_TRUE(wire::valid_command(CommandKind::velocity, frame));
  EXPECT_FALSE(wire::valid_command(CommandKind::lift, frame));
}

TEST(FrameCodec, RecognizesAllNonVelocityWritesAndHistoricalTails)
{
  for (auto tail : Bytes{0, 0x7D}) {
    expect_kind({0xAA,1,0xF4,0,0,0,0,0,0x5F,0xBB,tail}, CommandKind::arm);
    expect_kind({0x7B,0,0xB1,0,0,0,0,0,0,0xCA,tail}, CommandKind::security);
  }
  expect_kind({0xAA,0,0,6,0x22,1,0x87,0,8,0xBB,0x7D}, CommandKind::arm);
  expect_kind({0x7B,1,0xA0,0,0,0,0,0,0,0xDA,0x7D}, CommandKind::recharge);
  expect_kind(with_bcc({0x7B,4,1,12,34,56,0,0,0,0,0x7D}), CommandKind::rgb);
  expect_kind(with_bcc({0x7B,5,0,1,2,0,0,0,0,0,0x7D}), CommandKind::lift);
  expect_kind({0x7B,0,1,0,0,0,0,0,0,0x7A,0x7D}, CommandKind::velocity);
}

TEST(FrameCodec, RejectsBadLengthHeaderBccTailAndUnknownCommands)
{
  for (const auto & data : std::vector<Bytes>{
      {}, {0xAA}, Bytes(10, 0), Bytes(12, 0), Bytes(11, 0),
      {0x7B,0,0,0,0,0,0,0,0,0,0x7D},
      {0x7B,0,0,0,0,0,0,0,0,0x7B,0},
      {0xAA,1,0xF4,0,0,0,0,0,0x5E,0xBB,0},
      {0xAA,1,0xF4,0,0,0,0,0,0x5F,0xBC,0},
      {0x7B,0,0xB1,0,0,0,0,0,0,0xCA,0xFE},
      with_bcc({0x7B,2,0,0,0,0,0,0,0,0,0x7D}),
      with_bcc({0x7B,4,0,1,2,3,4,0,0,0,0x7D})})
  {
    CommandKind kind;
    EXPECT_FALSE(classify(data, kind));
  }
}

}  // namespace
}  // namespace controller

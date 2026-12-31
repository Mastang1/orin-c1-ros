#include <gtest/gtest.h>

#include "simulated_transport.hpp"
#include "controller_gateway/wire.hpp"

#include <vector>

namespace controller {
namespace {

using namespace northbound;
using wire::CommandKind;
using Bytes = std::vector<std::uint8_t>;

void expect_kind(const Bytes & data, CommandKind expected)
{
  EXPECT_EQ(expected, wire::classify_command(data.data(), data.size()));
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
      Bytes out(expected.size());
      std::size_t length = 0;
      ASSERT_EQ(Status::ok, peer.receive(out.data(), out.size(), length, Timeout(200)));
      EXPECT_EQ(expected.size(), length);
      EXPECT_EQ(expected, out);
    };
  check(zero);
  Bytes frame{0x7B,0,0,0,0xFA,0,0,0,0,0x81,0x7D};
  ASSERT_EQ(Status::ok, peer.send(frame.data(), frame.size()));
  check(positive);
  frame = {0x7B,0,0,0,0,0,0,0xFE,0x0C,0x89,0x7D};
  ASSERT_EQ(Status::ok, peer.send(frame.data(), frame.size()));
  check(yaw);
}

TEST(FrameCodec, PreservesSignedBigEndianVelocities)
{
  auto data = with_bcc({0x7B,1,1,0x80,0,0x7F,0xFF,0xFE,0x0C,0,0x7D});
  expect_kind(data, CommandKind::velocity);
  SimulatedTransport peer(SimulatedTransport::Mode::chassis);
  ASSERT_EQ(Status::ok, peer.open());
  ASSERT_EQ(Status::ok, peer.wait_ready(Timeout(0)));
  ASSERT_EQ(Status::ok, peer.send(data.data(), data.size()));
  Bytes feedback(24);
  std::size_t length = 0;
  ASSERT_EQ(Status::ok, peer.receive(feedback.data(), feedback.size(), length, Timeout(100)));
  ASSERT_EQ(feedback.size(), length);
  EXPECT_TRUE(std::equal(data.begin() + 3, data.begin() + 9, feedback.begin() + 2));
  EXPECT_TRUE(wire::valid_feedback(feedback.data(), length));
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
    expect_kind(data, CommandKind::invalid);
  }
}

TEST(FrameCodec, RejectsCorruptFeedbackAndWrongLengths)
{
  for (auto data : std::vector<Bytes>{
      {0x7B,0,0,0xC8,0,0,0,0,0,0,0,0,0x40,0,0,0,0,0,0,0,0x5D,0xC0,0x6E,0x7D},
      {0xFA,1,0xF4,3,0xE8,5,0xDC,7,0xD0,9,0xC4,0x0B,0xB8,0,0,0,0,0x94,0xFC},
      {0x7C,5,0xDC,4,1,1,0xA1,0x7F}})
  {
    ASSERT_TRUE(wire::valid_feedback(data.data(), data.size()));
    EXPECT_FALSE(wire::valid_feedback(data.data(), data.size() - 1));
    for (std::size_t i = 0; i < data.size(); ++i) {
      data[i] ^= 1;
      EXPECT_FALSE(wire::valid_feedback(data.data(), data.size()));
      data[i] ^= 1;
    }
  }
}

}  // namespace
}  // namespace controller

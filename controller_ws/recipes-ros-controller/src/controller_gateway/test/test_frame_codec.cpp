#include <gtest/gtest.h>

#include "controller_gateway/frame_codec.hpp"

namespace controller {
namespace {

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
  EXPECT_EQ(encode_feedback({}), zero);
  EXPECT_EQ(encode_feedback({250, 0, 0}), positive);
  EXPECT_EQ(encode_feedback({0, 0, -500}), yaw);
}

TEST(FrameCodec, PreservesSignedBigEndianVelocities)
{
  auto data = with_bcc({0x7B,1,1,0x80,0,0x7F,0xFF,0xFE,0x0C,0,0x7D});
  const auto command = classify_command(data);
  ASSERT_EQ(command.kind, Kind::velocity);
  EXPECT_EQ(command.velocity.x, -32768);
  EXPECT_EQ(command.velocity.y, 32767);
  EXPECT_EQ(command.velocity.yaw, -500);
  const auto feedback = encode_feedback(command.velocity);
  EXPECT_EQ(Bytes(feedback.begin()+2, feedback.begin()+8), Bytes(data.begin()+3, data.begin()+9));
}

TEST(FrameCodec, RecognizesAllNonVelocityWritesAndHistoricalTails)
{
  for (auto tail : Bytes{0, 0x7D}) {
    EXPECT_EQ(classify_command({0xAA,1,0xF4,0,0,0,0,0,0x5F,0xBB,tail}).kind, Kind::arm);
    EXPECT_EQ(classify_command({0x7B,0,0xB1,0,0,0,0,0,0,0xCA,tail}).kind, Kind::security);
  }
  EXPECT_EQ(classify_command({0xAA,0,0,6,0x22,1,0x87,0,8,0xBB,0x7D}).kind, Kind::arm);
  EXPECT_EQ(classify_command({0x7B,1,0xA0,0,0,0,0,0,0,0xDA,0x7D}).kind, Kind::recharge);
  EXPECT_EQ(classify_command(with_bcc({0x7B,4,1,12,34,56,0,0,0,0,0x7D})).kind, Kind::rgb);
  EXPECT_EQ(classify_command(with_bcc({0x7B,5,0,1,2,0,0,0,0,0,0x7D})).kind, Kind::lift);
  EXPECT_EQ(classify_command({0x7B,0,1,0,0,0,0,0,0,0x7A,0x7D}).kind, Kind::velocity);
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
    EXPECT_EQ(classify_command(data).kind, Kind::invalid);
  }
}

}  // namespace
}  // namespace controller

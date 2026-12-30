#include "controller_gateway/frame_codec.hpp"

#include <algorithm>
#include <cstddef>

namespace controller {
namespace {

std::uint8_t xor_bcc(const Bytes & bytes, std::size_t count)
{
  std::uint8_t value = 0;
  for (std::size_t i = 0; i < count; ++i) {
    value ^= bytes[i];
  }
  return value;
}

std::int16_t read_i16(const Bytes & bytes, std::size_t offset)
{
  const int raw = (bytes[offset] << 8) | bytes[offset + 1];
  return static_cast<std::int16_t>(raw >= 32768 ? raw - 65536 : raw);
}

void write_i16(Bytes & bytes, std::size_t offset, std::int16_t value)
{
  const auto bits = static_cast<std::uint16_t>(value);
  bytes[offset] = static_cast<std::uint8_t>(bits >> 8);
  bytes[offset + 1] = static_cast<std::uint8_t>(bits);
}

}  // namespace

Command classify_command(const Bytes & d)
{
  if (d.size() != 11) {
    return {Kind::invalid, "length"};
  }
  if (d[0] == 0xAA) {
    // Arm frames end at [9]. [10] is retained for logging only.
    if (d[8] != xor_bcc(d, 8)) {
      return {Kind::invalid, "bcc"};
    }
    if (d[9] != 0xBB) {
      return {Kind::invalid, "tail"};
    }
    return {Kind::arm};
  }
  if (d[0] != 0x7B) {
    return {Kind::invalid, "header"};
  }
  if (d[9] != xor_bcc(d, 9)) {
    return {Kind::invalid, "bcc"};
  }
  const auto padding_zero = [&d](std::size_t start) {
      return std::all_of(d.begin() + start, d.begin() + 9, [](auto b) {return b == 0;});
    };
  // Only the first safety write can retain an initial zero in [10].
  const bool safety = d[1] == 0 && (d[2] == 0xB0 || d[2] == 0xB1) && padding_zero(3);
  if (d[10] != 0x7D && !(safety && d[10] == 0)) {
    return {Kind::invalid, "tail"};
  }
  if (safety) {
    return {Kind::security};
  }
  if (d[1] == 1 && (d[2] == 0xA0 || d[2] == 0xA1) && padding_zero(3)) {
    return {Kind::recharge};
  }
  if (d[1] == 4 && d[2] <= 1 && padding_zero(6)) {
    return {Kind::rgb};
  }
  if (d[1] == 5 && d[2] == 0 && padding_zero(5)) {
    return {Kind::lift};
  }
  if (d[1] <= 1 && d[2] <= 1) {
    return {Kind::velocity, nullptr, {read_i16(d, 3), read_i16(d, 5), read_i16(d, 7)}};
  }
  return {Kind::invalid, "opcode_or_padding"};
}

Bytes encode_feedback(Velocity velocity)
{
  Bytes frame(24, 0);
  frame[0] = 0x7B;
  write_i16(frame, 2, velocity.x);
  write_i16(frame, 4, velocity.y);
  write_i16(frame, 6, velocity.yaw);
  write_i16(frame, 12, 16384);  // Static simulated accelerometer Z.
  write_i16(frame, 20, 24000);  // mV
  frame[22] = xor_bcc(frame, 22);
  frame[23] = 0x7D;
  return frame;
}

}  // namespace controller

#pragma once

#include <cstdint>
#include <vector>

namespace controller {

using Bytes = std::vector<std::uint8_t>;

struct Velocity {
  std::int16_t x = 0;
  std::int16_t y = 0;
  std::int16_t yaw = 0;
};

enum class Kind { invalid, arm, security, recharge, rgb, lift, velocity };

struct Command {
  Kind kind;
  const char * error = nullptr;
  Velocity velocity{};
};

Command classify_command(const Bytes & data);
Bytes encode_feedback(Velocity velocity);

}  // namespace controller

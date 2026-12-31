#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace controller {
namespace northbound {
namespace wire {

enum class CommandKind { invalid, velocity, arm, rgb, lift, recharge, security };

inline std::uint8_t bcc(const std::uint8_t* bytes, std::size_t count)
{
    std::uint8_t value = 0;
    for (std::size_t i = 0; i < count; ++i) {
        value ^= bytes[i];
    }
    return value;
}

inline CommandKind classify_command(const std::uint8_t* bytes, std::size_t length)
{
    if (!bytes || length != 11) {
        return CommandKind::invalid;
    }
    if (bytes[0] == 0xAA) {
        // Byte 10 is historical data outside the ten-byte arm protocol.
        return bytes[8] == bcc(bytes, 8) && bytes[9] == 0xBB
            ? CommandKind::arm : CommandKind::invalid;
    }
    if (bytes[0] != 0x7B || bytes[9] != bcc(bytes, 9)) {
        return CommandKind::invalid;
    }
    const auto zero_from = [bytes](std::size_t first) {
        return std::all_of(bytes + first, bytes + 9, [](std::uint8_t b) { return b == 0; });
    };
    if (bytes[1] == 0 && (bytes[2] == 0xB0 || bytes[2] == 0xB1) && zero_from(3)) {
        return bytes[10] == 0x7D || bytes[10] == 0 ? CommandKind::security : CommandKind::invalid;
    }
    if (bytes[10] != 0x7D) {
        return CommandKind::invalid;
    }
    if (bytes[1] <= 1 && bytes[2] <= 1) {
        return CommandKind::velocity;
    }
    if (bytes[1] == 4 && bytes[2] <= 1 && zero_from(6)) {
        return CommandKind::rgb;
    }
    if (bytes[1] == 5 && bytes[2] == 0 && zero_from(5)) {
        return CommandKind::lift;
    }
    if (bytes[1] == 1 && (bytes[2] == 0xA0 || bytes[2] == 0xA1) && zero_from(3)) {
        return CommandKind::recharge;
    }
    return CommandKind::invalid;
}

inline bool valid_feedback(const std::uint8_t* bytes, std::size_t n)
{
    if (!bytes) {
        return false;
    }
    const bool layout =
        (n == 24 && bytes[0] == 0x7B && bytes[23] == 0x7D) ||
        (n == 19 && bytes[0] == 0xFA && bytes[18] == 0xFC) ||
        (n == 8 && bytes[0] == 0x7C && bytes[7] == 0x7F);
    return layout && bytes[n - 2] == bcc(bytes, n - 2);
}

}  // namespace wire
}  // namespace northbound
}  // namespace controller

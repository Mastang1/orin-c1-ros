#pragma once

#include "controller_gateway/southbound_transport.hpp"

#include <algorithm>

namespace controller {
namespace southbound {
namespace wire {

inline std::uint8_t bcc(const std::uint8_t* bytes, std::size_t count)
{
    std::uint8_t value = 0;
    for (std::size_t i = 0; i < count; ++i) {
        value ^= bytes[i];
    }
    return value;
}

// The ROS bridge and IPCS must agree on the classification of the exact same bytes.
inline bool classify_command(const CommandFrame& bytes, CommandKind& kind)
{
    if (bytes[0] == 0xAA) {
        // Byte 10 is historical data outside the ten-byte arm protocol.
        kind = CommandKind::arm;
        return bytes[8] == bcc(bytes.data(), 8) && bytes[9] == 0xBB;
    }
    if (bytes[0] != 0x7B || bytes[9] != bcc(bytes.data(), 9)) {
        return false;
    }
    const auto zero_from = [&bytes](std::size_t first) {
        return std::all_of(bytes.begin() + first, bytes.begin() + 9,
                           [](std::uint8_t b) { return b == 0; });
    };
    if (bytes[1] == 0 && (bytes[2] == 0xB0 || bytes[2] == 0xB1) && zero_from(3)) {
        kind = CommandKind::security;
        return bytes[10] == 0x7D || bytes[10] == 0;
    }
    if (bytes[10] != 0x7D) {
        return false;
    }
    if (bytes[1] <= 1 && bytes[2] <= 1) {
        kind = CommandKind::velocity;
    } else if (bytes[1] == 4 && bytes[2] <= 1 && zero_from(6)) {
        kind = CommandKind::rgb;
    } else if (bytes[1] == 5 && bytes[2] == 0 && zero_from(5)) {
        kind = CommandKind::lift;
    } else if (bytes[1] == 1 && (bytes[2] == 0xA0 || bytes[2] == 0xA1) && zero_from(3)) {
        kind = CommandKind::recharge;
    } else {
        return false;
    }
    return true;
}

inline bool valid_command(CommandKind kind, const CommandFrame& bytes)
{
    CommandKind actual;
    return classify_command(bytes, actual) && kind == actual;
}

inline bool valid_feedback(const FeedbackFrame& frame)
{
    const auto& bytes = frame.bytes;
    const std::size_t n = frame.length;
    const bool layout =
        (n == 24 && bytes[0] == 0x7B && bytes[23] == 0x7D) ||
        (n == 19 && bytes[0] == 0xFA && bytes[18] == 0xFC) ||
        (n == 8 && bytes[0] == 0x7C && bytes[7] == 0x7F);
    return layout && bytes[n - 2] == bcc(bytes.data(), n - 2);
}

}  // namespace wire
}  // namespace southbound
}  // namespace controller

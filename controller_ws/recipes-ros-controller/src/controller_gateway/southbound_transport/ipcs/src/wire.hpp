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

// Validate the caller's classification without translating or rebuilding the frame.
inline bool valid_command(CommandKind kind, const CommandFrame& bytes)
{
    if (kind == CommandKind::arm) {
        // Byte 10 is historical data outside the ten-byte arm protocol.
        return bytes[0] == 0xAA && bytes[8] == bcc(bytes.data(), 8) && bytes[9] == 0xBB;
    }
    if (bytes[0] != 0x7B || bytes[9] != bcc(bytes.data(), 9)) {
        return false;
    }
    if (bytes[10] != 0x7D && !(kind == CommandKind::security && bytes[10] == 0)) {
        return false;
    }
    const auto zero_from = [&bytes](std::size_t first) {
        return std::all_of(bytes.begin() + first, bytes.begin() + 9,
                           [](std::uint8_t b) { return b == 0; });
    };
    switch (kind) {
    case CommandKind::velocity:
        return bytes[1] <= 1 && bytes[2] <= 1;
    case CommandKind::rgb:
        return bytes[1] == 4 && bytes[2] <= 1 && zero_from(6);
    case CommandKind::lift:
        return bytes[1] == 5 && bytes[2] == 0 && zero_from(5);
    case CommandKind::recharge:
        return bytes[1] == 1 && (bytes[2] == 0xA0 || bytes[2] == 0xA1) && zero_from(3);
    case CommandKind::security:
        return bytes[1] == 0 && (bytes[2] == 0xB0 || bytes[2] == 0xB1) && zero_from(3);
    default:
        return false;
    }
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

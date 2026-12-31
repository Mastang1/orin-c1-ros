#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace controller {
namespace southbound {

using Timeout = std::chrono::milliseconds;
enum class CommandKind { velocity, arm, rgb, lift, recharge, security };
using CommandFrame = std::array<std::uint8_t, 11>;

struct FeedbackFrame {
    std::array<std::uint8_t, 24> bytes{};
    std::size_t length = 0;
};

enum class Status {
    ok, invalid_argument, invalid_state, not_ready, timeout, invalid_frame,
    no_route, queue_full, no_buffer, submission_unknown, stopped, io_error
};

class ISouthboundTransport {
public:
    virtual ~ISouthboundTransport() noexcept = default;

    virtual Status open() noexcept = 0;
    virtual Status wait_ready(Timeout timeout) noexcept = 0;
    virtual Status send(CommandKind kind, const CommandFrame& frame) noexcept = 0;
    virtual Status receive(FeedbackFrame& out, Timeout timeout) noexcept = 0;
    virtual Status stop(Timeout timeout) noexcept = 0;
};

}  // namespace southbound
}  // namespace controller

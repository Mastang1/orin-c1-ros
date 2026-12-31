#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace controller {
namespace southbound {

using Timeout = std::chrono::milliseconds;

enum class Status {
    ok, invalid_argument, invalid_state, not_ready, timeout, message_too_large,
    buffer_too_small, no_route, queue_full, no_buffer, submission_unknown, stopped, io_error
};

class ISouthboundTransport {
public:
    virtual ~ISouthboundTransport() noexcept = default;

    virtual Status open() noexcept = 0;
    virtual Status wait_ready(Timeout timeout) noexcept = 0;
    // One call submits one nonempty message. The caller retains ownership of data.
    virtual Status send(const std::uint8_t* data, std::size_t length) noexcept = 0;

    // One consumer. On success length is the number of bytes copied. On
    // buffer_too_small it is the required size and the message remains queued.
    // All other failures set length to zero. No partial messages are written.
    virtual Status receive(std::uint8_t* data, std::size_t capacity,
                           std::size_t& length, Timeout timeout) noexcept = 0;
    virtual Status stop(Timeout timeout) noexcept = 0;
};

}  // namespace southbound
}  // namespace controller

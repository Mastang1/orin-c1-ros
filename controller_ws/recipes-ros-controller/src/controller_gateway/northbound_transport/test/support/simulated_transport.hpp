#pragma once

#include "controller_gateway/southbound_transport.hpp"

#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <vector>

namespace controller {
namespace northbound {

using southbound::Status;
using southbound::Timeout;

// Test peer. The default mode has no automatic source, so idle RX is observable.
class SimulatedTransport final : public southbound::ISouthboundTransport {
public:
    using Bytes = std::vector<std::uint8_t>;
    enum class Mode { manual, passive, chassis };
    explicit SimulatedTransport(Mode mode = Mode::manual, const char* trace_path = nullptr);
    ~SimulatedTransport() noexcept override;

    Status open() noexcept override;
    Status wait_ready(Timeout timeout) noexcept override;
    Status send(const std::uint8_t* data, std::size_t length) noexcept override;
    Status receive(std::uint8_t* data, std::size_t capacity,
                   std::size_t& length, Timeout timeout) noexcept override;
    Status stop(Timeout timeout) noexcept override;

    bool inject(const Bytes& bytes);
    bool take_sent(Bytes& bytes);

private:
    using Clock = std::chrono::steady_clock;
    enum class State { idle, opened, ready, stopped };
    std::mutex mutex_;
    std::condition_variable changed_;
    State state_ = State::idle;
    std::deque<Bytes> incoming_;
    std::deque<Bytes> sent_;

    const Mode mode_;
    std::FILE* trace_ = nullptr;
    Clock::time_point next_;
    Bytes chassis_;
};

}  // namespace northbound
}  // namespace controller

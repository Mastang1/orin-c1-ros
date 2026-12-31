#pragma once

#include "controller_gateway/southbound_transport.hpp"

#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <utility>

namespace controller {
namespace southbound {

// Test peer. The default mode has no automatic source, so idle RX is observable.
class SimulatedTransport final : public ISouthboundTransport {
public:
    enum class Mode { manual, passive, chassis };
    explicit SimulatedTransport(Mode mode = Mode::manual, const char* trace_path = nullptr);
    ~SimulatedTransport() noexcept override;

    Status open() noexcept override;
    Status wait_ready(Timeout timeout) noexcept override;
    Status send(CommandKind kind, const CommandFrame& frame) noexcept override;
    Status receive(FeedbackFrame& out, Timeout timeout) noexcept override;
    Status stop(Timeout timeout) noexcept override;

    bool inject(const FeedbackFrame& frame);
    bool take_sent(CommandKind& kind, CommandFrame& frame);

private:
    using Clock = std::chrono::steady_clock;
    enum class State { idle, opened, ready, stopped };
    std::mutex mutex_;
    std::condition_variable changed_;
    State state_ = State::idle;
    std::deque<FeedbackFrame> incoming_;
    std::deque<std::pair<CommandKind, CommandFrame>> sent_;

    const Mode mode_;
    std::FILE* trace_ = nullptr;
    Clock::time_point next_;
    FeedbackFrame chassis_;
};

}  // namespace southbound
}  // namespace controller

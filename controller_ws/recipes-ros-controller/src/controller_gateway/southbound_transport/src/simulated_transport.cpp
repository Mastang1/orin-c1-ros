#include "controller_gateway/simulated_transport.hpp"
#include "controller_gateway/wire.hpp"

#include <algorithm>
#include <stdexcept>

namespace controller {
namespace southbound {

SimulatedTransport::SimulatedTransport(Mode mode, const char* trace_path)
    : mode_(mode)
{
    if (trace_path) {
        trace_ = std::fopen(trace_path, "wbx");
        if (!trace_) {
            throw std::runtime_error("Cannot create simulated TX trace");
        }
    }
    chassis_.length = 24;
    chassis_.bytes[0] = 0x7B;
    chassis_.bytes[12] = 0x40;  // Static accelerometer Z.
    chassis_.bytes[20] = 0x5D;  // 24000 mV, big endian.
    chassis_.bytes[21] = 0xC0;
    chassis_.bytes[23] = 0x7D;
}

SimulatedTransport::~SimulatedTransport() noexcept
{
    stop(Timeout(0));
    if (trace_) {
        std::fclose(trace_);
    }
}

Status SimulatedTransport::open() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::idle) {
        return Status::invalid_state;
    }
    state_ = State::opened;
    return Status::ok;
}

Status SimulatedTransport::wait_ready(Timeout timeout) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (timeout.count() < 0) {
        return Status::invalid_argument;
    }
    if (state_ == State::opened) {
        state_ = State::ready;
        next_ = Clock::now();
    }
    return state_ == State::ready ? Status::ok : Status::invalid_state;
}

Status SimulatedTransport::send(CommandKind kind, const CommandFrame& frame) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::ready) {
        return Status::invalid_state;
    }
    if (trace_ && std::fwrite(frame.data(), 1, frame.size(), trace_) != frame.size()) {
        return Status::io_error;
    }
    if (mode_ == Mode::chassis && kind == CommandKind::velocity) {
        std::copy_n(frame.begin() + 3, 6, chassis_.bytes.begin() + 2);
    }
    if (mode_ == Mode::manual) {
        if (sent_.size() == 64) {
            return Status::queue_full;
        }
        try {
            sent_.emplace_back(kind, frame);
        } catch (...) {
            return Status::no_buffer;
        }
    }
    return Status::ok;
}

Status SimulatedTransport::receive(FeedbackFrame& out, Timeout timeout) noexcept
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (state_ != State::ready) {
        return state_ == State::stopped ? Status::stopped : Status::invalid_state;
    }
    const auto now = Clock::now();
    if (timeout.count() < 0 ||
        timeout > std::chrono::duration_cast<Timeout>(Clock::time_point::max() - now)) {
        return Status::invalid_argument;
    }
    const auto deadline = now + timeout;
    changed_.wait_until(lock, mode_ == Mode::chassis ? std::min(next_, deadline) : deadline,
                        [this] { return !incoming_.empty() || state_ == State::stopped; });
    if (state_ == State::stopped) {
        return Status::stopped;
    }
    if (!incoming_.empty()) {
        out = incoming_.front();
        incoming_.pop_front();
        return Status::ok;
    }
    if (mode_ != Mode::chassis || Clock::now() < next_) {
        return Status::timeout;
    }
    // The optional 50 Hz source exists only in the WSL test peer.
    next_ += Timeout(20);
    if (next_ <= Clock::now()) {
        next_ = Clock::now() + Timeout(20);
    }
    chassis_.bytes[22] = wire::bcc(chassis_.bytes.data(), 22);
    out = chassis_;
    return Status::ok;
}

Status SimulatedTransport::stop(Timeout) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = State::stopped;
    changed_.notify_all();
    return Status::ok;
}

bool SimulatedTransport::inject(const FeedbackFrame& frame)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::ready || frame.length > frame.bytes.size() || incoming_.size() == 64) {
        return false;
    }
    incoming_.push_back(frame);
    changed_.notify_one();
    return true;
}

bool SimulatedTransport::take_sent(CommandKind& kind, CommandFrame& frame)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (sent_.empty()) {
        return false;
    }
    kind = sent_.front().first;
    frame = sent_.front().second;
    sent_.pop_front();
    return true;
}

}  // namespace southbound
}  // namespace controller

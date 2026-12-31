#include "simulated_transport.hpp"
#include "controller_gateway/wire.hpp"

#include <algorithm>
#include <stdexcept>

namespace controller {
namespace northbound {

SimulatedTransport::SimulatedTransport(Mode mode, const char* trace_path)
    : mode_(mode), chassis_(24, 0)
{
    if (trace_path) {
        trace_ = std::fopen(trace_path, "wbx");
        if (!trace_) {
            throw std::runtime_error("Cannot create simulated TX trace");
        }
    }
    chassis_[0] = 0x7B;
    chassis_[12] = 0x40;  // Static accelerometer Z.
    chassis_[20] = 0x5D;  // 24000 mV, big endian.
    chassis_[21] = 0xC0;
    chassis_[23] = 0x7D;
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

Status SimulatedTransport::send(const std::uint8_t* data, std::size_t length) noexcept
{
    if (!data || length == 0) {
        return Status::invalid_argument;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::ready) {
        return Status::invalid_state;
    }
    if (trace_ && std::fwrite(data, 1, length, trace_) != length) {
        return Status::io_error;
    }
    if (mode_ == Mode::chassis && wire::classify_command(data, length) == wire::CommandKind::velocity) {
        std::copy_n(data + 3, 6, chassis_.begin() + 2);
    }
    if (mode_ == Mode::manual) {
        if (sent_.size() == 64) {
            return Status::queue_full;
        }
        try {
            sent_.emplace_back(data, data + length);
        } catch (...) {
            return Status::no_buffer;
        }
    }
    return Status::ok;
}

Status SimulatedTransport::receive(std::uint8_t* data, std::size_t capacity,
                                   std::size_t& length, Timeout timeout) noexcept
{
    length = 0;
    if (!data || capacity == 0) {
        return Status::invalid_argument;
    }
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
    const bool automatic = incoming_.empty();
    if (automatic && (mode_ != Mode::chassis || Clock::now() < next_)) {
        return Status::timeout;
    }
    const auto& message = automatic ? chassis_ : incoming_.front();
    length = message.size();
    if (length > capacity) {
        return Status::buffer_too_small;
    }
    if (!automatic) {
        std::copy(message.begin(), message.end(), data);
        incoming_.pop_front();
        return Status::ok;
    }
    // The optional 50 Hz source exists only in the WSL test peer.
    next_ += Timeout(20);
    if (next_ <= Clock::now()) {
        next_ = Clock::now() + Timeout(20);
    }
    chassis_[22] = wire::bcc(chassis_.data(), 22);
    std::copy(chassis_.begin(), chassis_.end(), data);
    return Status::ok;
}

Status SimulatedTransport::stop(Timeout) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = State::stopped;
    changed_.notify_all();
    return Status::ok;
}

bool SimulatedTransport::inject(const Bytes& bytes)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::ready || incoming_.size() == 64) {
        return false;
    }
    incoming_.push_back(bytes);
    changed_.notify_one();
    return true;
}

bool SimulatedTransport::take_sent(Bytes& bytes)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (sent_.empty()) {
        return false;
    }
    bytes.swap(sent_.front());
    sent_.pop_front();
    return true;
}

}  // namespace northbound
}  // namespace controller

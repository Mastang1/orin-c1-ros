#include "controller_gateway/ipcs_transport.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

extern "C" {
#include <stddef.h>
#include <stdint.h>
#include <ipc-types.h>
#include <ipc-shm.h>
#include "ipcs_Ip_Cfg.h"
}

#ifndef INSTANCE
#define INSTANCE 1
#endif
#ifndef CHANNEL
#define CHANNEL 1
#endif

namespace controller {
namespace southbound {
namespace {

static_assert(INSTANCE >= 0 && INSTANCE < IPC_SHM_MAX_INSTANCES, "invalid IPCS instance");
static_assert(CHANNEL >= 0 && CHANNEL < IPC_SHM_MAX_CHANNELS, "invalid IPCS channel");
constexpr std::uint8_t instance_id = INSTANCE;
constexpr int channel_id = CHANNEL;
using Clock = std::chrono::steady_clock;

std::size_t channel_capacity()
{
    const auto& config = ipcs_shm_instances_cfg;
    if (instance_id >= config.num_instances) {
        return 0;
    }
    const auto& instance = config.shm_cfg[instance_id];
    if (channel_id >= instance.num_channels || instance.inter_core_rx_irq == IPC_IRQ_NONE) {
        return 0;
    }
    const auto& channel = instance.channels[channel_id];
    if (channel.type != IPC_SHM_MANAGED) {
        return 0;
    }
    const auto& managed = channel.ch.managed;
    std::size_t capacity = 0;
    for (int i = 0; i < managed.num_pools; ++i) {
        capacity = std::max<std::size_t>(capacity, managed.pools[i].buf_size);
    }
    return capacity;
}

bool deadline_for(Timeout timeout, Clock::time_point& deadline)
{
    const auto now = Clock::now();
    if (timeout.count() < 0 ||
        timeout > std::chrono::duration_cast<Timeout>(Clock::time_point::max() - now)) {
        return false;
    }
    deadline = now + timeout;
    return true;
}

enum class Phase { idle, opening, waiting, ready, failed, stopping, stopped };

struct Event {
    std::vector<std::uint8_t> bytes;
    std::size_t length = 0;
    bool ready = false;
};

// IPCS initializes and frees all EB instances as a single process-wide device.
// The gate protects the owner, all session fields and entry into driver calls.
struct Session;
std::mutex gate;
std::condition_variable changed;
Session* owner = nullptr;
bool unavailable = false;

struct Session {
    Phase phase = Phase::idle;
    bool sending = false;
    unsigned callbacks = 0;
    std::uint64_t generation = 0;
    std::array<Event, 64> events;
    std::size_t head = 0;
    std::size_t count = 0;
    bool overflow = false;
    bool report_before_pop = true;
    Status shutdown_result = Status::ok;

    void reset(Phase next)
    {
        phase = next;
        ++generation;
        head = count = 0;
        overflow = false;
        report_before_pop = true;
        changed.notify_all();
    }

    void fail()
    {
        if (phase == Phase::stopping) {
            shutdown_result = Status::io_error;
        } else {
            reset(Phase::failed);
        }
    }

    // Reserve in arrival order. A slot becomes readable only after ReleaseBuf.
    Event* enqueue(const volatile std::uint8_t* src, std::size_t size)
    {
        if (count == events.size()) {
            overflow = true;
            return nullptr;
        }
        auto& event = events[(head + count) % events.size()];
        event.ready = false;
        event.length = size;
        if (size <= event.bytes.size()) {
            // UIO requires bytewise loads. Never read an oversized descriptor.
            for (std::size_t i = 0; i < size; ++i) {
                event.bytes[i] = src[i];
            }
        }
        ++count;
        return &event;
    }

    Status probe(bool allow_ready)
    {
        switch (phase) {
        case Phase::idle:
        case Phase::opening:
            return Status::invalid_state;
        case Phase::stopping:
        case Phase::stopped:
            return Status::stopped;
        case Phase::failed:
            return Status::io_error;
        case Phase::waiting:
            if (!allow_ready) {
                return Status::not_ready;
            }
            break;
        case Phase::ready:
            break;
        }
        const int rc = ipcsShmIsRemoteReady(instance_id);
        if (rc == -EAGAIN) {
            if (phase == Phase::ready) {
                reset(Phase::waiting);
            }
            return Status::not_ready;
        }
        if (rc != 0) {
            reset(Phase::failed);
            return Status::io_error;
        }
        phase = Phase::ready;
        return Status::ok;
    }
};

void receive_managed(std::uint8_t instance, int channel, void* buffer, std::size_t size)
{
    std::unique_lock<std::mutex> lock(gate);
    Session* const session = owner;
    if (!session) {
        // Free has started. No IPCS call or access to a mapping is safe here.
        return;
    }
    ++session->callbacks;
    const bool selected = instance == instance_id && channel == channel_id;
    const bool accept = selected && session->phase == Phase::ready;
    const auto generation = session->generation;
    Event* const event = accept && buffer
        ? session->enqueue(static_cast<const volatile std::uint8_t*>(buffer), size) : nullptr;
    lock.unlock();

    // Every EB managed channel is active, even when its data is not selected.
    const int rc = buffer ? ipcsShmReleaseBuf(instance, channel, buffer) : -EINVAL;

    lock.lock();
    if (rc != 0) {
        session->fail();
    } else if (event && generation == session->generation) {
        event->ready = true;
    }
    --session->callbacks;
    changed.notify_all();
}

Status submit(const std::uint8_t* data, std::size_t length)
{
    void* buffer = ipcsShmAcquireBuf(instance_id, channel_id, length);
    if (!buffer) {
        return Status::no_buffer;
    }
    auto* dest = static_cast<volatile std::uint8_t*>(buffer);
    for (std::size_t i = 0; i < length; ++i) {
        dest[i] = data[i];
    }
    const int rc = ipcsShmTx(instance_id, channel_id, buffer, length);
    // ReleaseBuf accepts only remote RX buffers. Never return a local TX buffer there.
    if (rc == 0) {
        return Status::ok;
    }
    if (rc == -ENOMEM) {
        return Status::queue_full;
    }
    return rc == -EINVAL ? Status::io_error : Status::submission_unknown;
}

}  // namespace

struct IpcsTransport::State {
    Session session;
    std::thread lifecycle;

    // Keep blocking UIO startup and shutdown outside the gate. Free joins IRQ threads.
    void run()
    {
        const int rc = ipcsShmInit(&ipcs_shm_instances_cfg);
        std::unique_lock<std::mutex> lock(gate);
        if (rc != 0) {
            // A partial init can leave a pointer to an unmapped instance. Neither
            // Free nor another Init is safe until the process has been restarted.
            unavailable = true;
            owner = nullptr;
            changed.wait(lock, [this] { return session.callbacks == 0; });
            session.reset(Phase::stopped);
            return;
        }
        if (session.phase == Phase::opening) {
            session.reset(Phase::waiting);
        }
        changed.wait(lock, [this] {
            return session.phase == Phase::stopping && !session.sending && session.callbacks == 0;
        });
        owner = nullptr;
        unavailable = true;
        lock.unlock();
        ipcsShmFree();
        lock.lock();
        // The supplied UIO implementation closes its fds but retains its open flag.
#ifndef R680A_SINGLE_USE_UIO
        unavailable = false;
#endif
        session.reset(Phase::stopped);
    }
};

IpcsTransport::IpcsTransport() : state_(new State) {}

IpcsTransport::~IpcsTransport() noexcept
{
    stop(Timeout(0));
    if (state_->lifecycle.joinable()) {
        state_->lifecycle.join();
    }
}

Status IpcsTransport::open() noexcept
{
    std::unique_lock<std::mutex> lock(gate);
    auto& s = state_->session;
    if (s.phase != Phase::idle || owner || unavailable) {
        return Status::invalid_state;
    }
    const std::size_t capacity = channel_capacity();
    if (capacity == 0) {
        return Status::no_route;
    }
    // Allocate once, outside the driver's callback and before publishing the owner.
    try {
        for (auto& event : s.events) {
            event.bytes.resize(capacity);
        }
    } catch (...) {
        return Status::no_buffer;
    }
    s.phase = Phase::opening;
    owner = &s;
    try {
        state_->lifecycle = std::thread(&State::run, state_.get());
    } catch (...) {
        owner = nullptr;
        s.phase = Phase::idle;
        return Status::no_buffer;
    }
    changed.wait(lock, [&s] { return s.phase != Phase::opening; });
    return s.phase == Phase::waiting ? Status::ok : Status::io_error;
}

Status IpcsTransport::wait_ready(Timeout timeout) noexcept
{
    Clock::time_point deadline;
    if (!deadline_for(timeout, deadline)) {
        return Status::invalid_argument;
    }
    std::unique_lock<std::mutex> lock(gate);
    for (;;) {
        const Status status = state_->session.probe(true);
        if (status != Status::not_ready || timeout.count() == 0) {
            return status;
        }
        const auto now = Clock::now();
        if (now >= deadline) {
            return Status::timeout;
        }
        // The peer ready bit has no notification. Sleep between bounded probes.
        changed.wait_until(lock, std::min(deadline, now + Timeout(10)));
    }
}

Status IpcsTransport::send(const std::uint8_t* data, std::size_t length) noexcept
{
    if (!data || length == 0) {
        return Status::invalid_argument;
    }
    std::unique_lock<std::mutex> lock(gate);
    auto& s = state_->session;
    const Status status = s.probe(false);
    if (status != Status::ok) {
        return status;
    }
    if (s.sending) {
        return Status::invalid_state;
    }
    if (length > s.events.front().bytes.size()) {
        return Status::message_too_large;
    }
    // One producer. A synchronous callback from Tx must be able to enter the gate.
    s.sending = true;
    lock.unlock();
    const Status result = submit(data, length);
    lock.lock();
    s.sending = false;
    if (result != Status::ok && result != Status::no_buffer) {
        // No driver API reclaims a local buffer after a failed submission.
        s.fail();
    }
    changed.notify_all();
    return result;
}

Status IpcsTransport::receive(std::uint8_t* data, std::size_t capacity,
                              std::size_t& length, Timeout timeout) noexcept
{
    length = 0;
    Clock::time_point deadline;
    if (!data || capacity == 0 || !deadline_for(timeout, deadline)) {
        return Status::invalid_argument;
    }
    std::unique_lock<std::mutex> lock(gate);
    auto& s = state_->session;
    for (;;) {
        const Status status = s.probe(false);
        if (status != Status::ok) {
            return status;
        }
        // A sustained overload must still let the consumer drain older frames.
        if (s.overflow && s.report_before_pop) {
            s.overflow = false;
            s.report_before_pop = false;
            return Status::queue_full;
        }
        if (s.count != 0 && s.events[s.head].ready) {
            const auto& event = s.events[s.head];
            const bool oversized = event.length > event.bytes.size();
            if (!oversized && event.length > capacity) {
                length = event.length;
                s.report_before_pop = false;
                return Status::buffer_too_small;
            }
            s.head = (s.head + 1) % s.events.size();
            --s.count;
            s.report_before_pop = true;
            if (oversized) {
                return Status::message_too_large;
            }
            length = event.length;
            std::copy_n(event.bytes.data(), length, data);
            return Status::ok;
        }
        const auto now = Clock::now();
        if (now >= deadline) {
            return Status::timeout;
        }
        changed.wait_until(lock, std::min(deadline, now + Timeout(10)));
    }
}

Status IpcsTransport::stop(Timeout timeout) noexcept
{
    Clock::time_point deadline;
    if (!deadline_for(timeout, deadline)) {
        return Status::invalid_argument;
    }
    std::unique_lock<std::mutex> lock(gate);
    auto& s = state_->session;
    if (s.phase == Phase::idle || s.phase == Phase::stopped) {
        return s.shutdown_result;
    }
    if (s.phase == Phase::opening) {
        return Status::invalid_state;
    }
    if (s.phase != Phase::stopping) {
        s.reset(Phase::stopping);
    }
    const bool stopped = changed.wait_until(lock, deadline, [&s] {
        return s.phase == Phase::stopped;
    });
    return stopped ? s.shutdown_result : Status::timeout;
}

}  // namespace southbound
}  // namespace controller

// C symbols referenced by the shared EB-generated configuration.
extern "C" {
const void* demoIpcCbArg = nullptr;
const void* sysTestMngChanArg = nullptr;
const void* sysTestUnmChanArg = nullptr;

void demoIpcDataCb(void*, uint8 instance, int channel, void* buffer, size_t size)
{
    controller::southbound::receive_managed(instance, channel, buffer, size);
}

void sysTestMngChanCb(void*, uint8 instance, int channel, void* buffer, size_t size)
{
    controller::southbound::receive_managed(instance, channel, buffer, size);
}

void sysTestUnmChanCb(void*, uint8, int, void*)
{
    // Unmanaged notifications have no length or per-frame ownership.
}
}

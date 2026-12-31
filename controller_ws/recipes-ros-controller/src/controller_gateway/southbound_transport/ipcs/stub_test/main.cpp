#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

namespace {
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::milliseconds;

struct Options {
    int instance = -1;
    int channel = -1;
    int wait_ms = 1000;
    std::vector<uint8_t> bytes;
};

Options options;  // Immutable from before init until all driver threads have stopped.
volatile std::sig_atomic_t stopping = 0;
std::atomic<bool> rx_error(false);
// The driver disallows concurrent access to a channel. Local loopback can
// invoke a receive callback synchronously inside Tx.
std::recursive_mutex channel_lock;
bool closing = false;  // Protected by channel_lock.

void stop(int) { stopping = 1; }

const IPCS_SHM_CHANNEL_CFG_TYPE *channel(int instance, int id)
{
    const auto &cfg = ipcs_shm_instances_cfg;
    if (instance < 0 || instance >= cfg.num_instances)
        return nullptr;
    const auto &item = cfg.shm_cfg[instance];
    if (id < 0 || id >= item.num_channels)
        return nullptr;
    return &item.channels[id];
}

size_t capacity(const IPCS_SHM_CHANNEL_CFG_TYPE &item)
{
    if (item.type == IPC_SHM_UNMANAGED)
        return item.ch.unmanaged.size;
    const auto &managed = item.ch.managed;
    // The driver requires pools in ascending order.
    return managed.num_pools > 0 ? managed.pools[managed.num_pools - 1].buf_size : 0;
}

bool decimal(const char *arg, int &value)
{
    if (!*arg || std::strspn(arg, "0123456789") != std::strlen(arg))
        return false;
    errno = 0;
    long number = std::strtol(arg, nullptr, 10);
    if (errno || number > 3600000)
        return false;
    value = static_cast<int>(number);
    return true;
}

bool parse_hex(const char *text)
{
    // Accept contiguous bytes or whitespace between complete pairs.
    const char *digits = "0123456789abcdefABCDEF";
    while (*text) {
        text += std::strspn(text, " \t");
        if (!*text)
            break;
        if (!std::strchr(digits, text[0]) || !text[1] || !std::strchr(digits, text[1]))
            return false;
        const char pair[] = {text[0], text[1], 0};
        options.bytes.push_back(static_cast<uint8_t>(std::strtoul(pair, nullptr, 16)));
        text += 2;
    }
    return !options.bytes.empty();
}

bool parse(int argc, char **argv)
{
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 == argc)
            return false;
        const char *key = argv[i];
        const char *value = argv[i + 1];
        if (!std::strcmp(key, "--instance") && options.instance < 0) {
            if (!decimal(value, options.instance))
                return false;
        } else if (!std::strcmp(key, "--channel") && options.channel < 0) {
            if (!decimal(value, options.channel))
                return false;
        } else if (!std::strcmp(key, "--wait-ms")) {
            if (!decimal(value, options.wait_ms))
                return false;
        } else if (!std::strcmp(key, "--hex") && options.bytes.empty()) {
            if (!parse_hex(value))
                return false;
        } else {
            return false;
        }
    }
    return options.instance >= 0 && options.channel >= 0;
}

void print_frame(const char *direction, const uint8_t *bytes, size_t size)
{
    std::printf("%s instance=%d channel=%d size=%zu hex=", direction,
                options.instance, options.channel, size);
    for (size_t i = 0; i < size; ++i)
        std::printf("%s%02X", i ? " " : "", static_cast<unsigned>(bytes[i]));
    std::puts("");
    std::fflush(stdout);
}

void receive(uint8_t instance, int id, void *buf, size_t size, bool managed)
{
    std::lock_guard<std::recursive_mutex> guard(channel_lock);
    if (closing)
        return;
    const auto *item = channel(instance, id);
    const bool selected = instance == options.instance && id == options.channel;
    uint8_t copy[4096];  // Largest managed pool in the two EB instances.
    const bool valid = item && buf && size && size <= capacity(*item) && size <= sizeof copy;
    if (selected && valid) {
        // Use byte accesses: UIO mappings need not support unaligned wide reads.
        const volatile uint8_t *source = static_cast<const volatile uint8_t *>(buf);
        for (size_t i = 0; i < size; ++i)
            copy[i] = source[i];
    }
    // All configured channels are active, including those not being displayed.
    if (managed && buf) {
        int result = ipcsShmReleaseBuf(instance, id, buf);
        if (result) {
            std::fprintf(stderr, "ipcsShmReleaseBuf(%u,%d) failed: %d\n", instance, id, result);
            rx_error = true;
        }
    }
    if (!valid) {
        std::fprintf(stderr, "Invalid RX instance=%u channel=%d size=%zu\n", instance, id, size);
        rx_error = true;
    } else if (selected) {
        print_frame("RX", copy, size);
    }
}

int transmit(bool managed)
{
    const uint8_t instance = static_cast<uint8_t>(options.instance);
    const int id = options.channel;
    const size_t size = options.bytes.size();
    std::lock_guard<std::recursive_mutex> guard(channel_lock);
    void *buf = managed ? ipcsShmAcquireBuf(instance, id, size)
                        : ipcsShmUnmanagedAcquire(instance, id);
    if (!buf)
        return -ENOMEM;
    volatile uint8_t *dest = static_cast<volatile uint8_t *>(buf);
    for (size_t i = 0; i < size; ++i)
        dest[i] = options.bytes[i];
    // ReleaseBuf is only for remote RX buffers, never for a local TX buffer.
    int result = managed ? ipcsShmTx(instance, id, buf, size) : ipcsShmUnmanagedTx(instance, id);
    if (!result)
        print_frame("TX", options.bytes.data(), size);
    return result;
}

int run(bool managed)
{
    const auto instance = static_cast<uint8_t>(options.instance);
    const auto deadline = Clock::now() + Milliseconds(3000);
    while (!stopping && !rx_error) {
        int result = ipcsShmIsRemoteReady(instance);
        if (!result)
            break;
        if (result != -EAGAIN || Clock::now() >= deadline) {
            std::fprintf(stderr, "ipcsShmIsRemoteReady(%u) failed: %d\n", instance, result);
            return 1;
        }
        std::this_thread::sleep_for(Milliseconds(10));
    }
    if (!stopping && !rx_error && !options.bytes.empty()) {
        int result = transmit(managed);
        if (result) {
            std::fprintf(stderr, "Send failed: %d\n", result);
            return 1;
        }
    }
    // Both supplied instances use RX interrupts. Poll only for a no-IRQ config.
    const bool poll = ipcs_shm_instances_cfg.shm_cfg[instance].inter_core_rx_irq == IPC_IRQ_NONE;
    const auto end = Clock::now() + Milliseconds(options.wait_ms);
    while (!stopping && !rx_error && Clock::now() < end) {
        if (poll) {
            int result = ipcsShmPollChannels(instance);
            if (result < 0) {
                std::fprintf(stderr, "ipcsShmPollChannels failed: %d\n", result);
                return 1;
            }
        }
        std::this_thread::sleep_for(Milliseconds(5));
    }
    return 0;
}
}  // namespace

extern "C" {
const void *demoIpcCbArg = nullptr;
const void *sysTestMngChanArg = nullptr;
const void *sysTestUnmChanArg = nullptr;

void demoIpcDataCb(void *, uint8 instance, int id, void *buf, size_t size)
{
    receive(instance, id, buf, size, true);
}

void sysTestMngChanCb(void *, uint8 instance, int id, void *buf, size_t size)
{
    receive(instance, id, buf, size, true);
}

void sysTestUnmChanCb(void *, uint8 instance, int id, void *mem)
{
    const auto *item = channel(instance, id);
    receive(instance, id, mem, item ? item->ch.unmanaged.size : 0, false);
}
}

int main(int argc, char **argv)
{
    if (!parse(argc, argv)) {
        std::fprintf(stderr, "Usage: %s --instance N --channel N [--hex '00 AB'] "
                             "[--wait-ms 0..3600000]\n", argv[0]);
        return 2;
    }
    const auto *item = channel(options.instance, options.channel);
    if (!item) {
        std::fputs("Unknown instance or channel\n", stderr);
        return 2;
    }
    const bool managed = item->type == IPC_SHM_MANAGED;
    const size_t limit = capacity(*item);
    if (options.bytes.size() > limit) {
        std::fprintf(stderr, "Payload exceeds channel capacity %zu\n", limit);
        return 2;
    }
    // Unmanaged notifications convey no length. Clear the unused tail.
    if (!managed && !options.bytes.empty())
        options.bytes.resize(limit, 0);
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    int result = ipcsShmInit(&ipcs_shm_instances_cfg);
    if (result) {
        std::fprintf(stderr, "ipcsShmInit failed: %d\n", result);
        return 1;
    }
    result = run(managed);
    // Drain callbacks before Free clears instance state. Free joins the IRQ
    // threads, so never hold channel_lock across it.
    {
        std::lock_guard<std::recursive_mutex> guard(channel_lock);
        closing = true;
    }
    ipcsShmFree();
    return rx_error ? 1 : result;
}

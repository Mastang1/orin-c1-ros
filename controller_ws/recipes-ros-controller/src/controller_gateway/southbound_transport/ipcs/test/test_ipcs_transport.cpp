#include "controller_gateway/ipcs_transport.hpp"

extern "C" {
#include <ipc-shm.h>
}

#include <gtest/gtest.h>

#include <atomic>
#include <cerrno>
#include <future>
#include <numeric>
#include <thread>
#include <vector>

namespace {
using namespace controller::southbound;
using Bytes = std::vector<uint8_t>;

const Timeout immediate(0);
const Bytes sample{0, 0xFF, 0, 0x84, 0x21, 0};
const Bytes marker{0x80};

// Only replace the C driver calls. Inject through the callbacks registered by the EB config.
struct Driver {
    const IPCS_SHM_INSTANCES_CFG_TYPE* config = nullptr;
    bool ready = true;
    bool exhausted = false;
    bool synchronous_rx = false;
    int tx_result = 0;
    int release_result = 0;
    Bytes tx;
    std::vector<Bytes> writes;
    unsigned acquisitions = 0;
    void* pending = nullptr;
    int rx_channel = 0;
    unsigned releases = 0;
    std::atomic<unsigned> frees{0};
    bool block_release = false;
    std::promise<void> entered;
    std::promise<void> resume;

    std::size_t capacity() const
    {
        const auto& managed = config->shm_cfg[INSTANCE].channels[CHANNEL].ch.managed;
        return managed.pools[managed.num_pools - 1].buf_size;
    }

    void inject(Bytes data, int channel = CHANNEL)
    {
        ASSERT_NE(nullptr, config);
        const auto& managed = config->shm_cfg[INSTANCE].channels[channel].ch.managed;
        ASSERT_NE(nullptr, managed.rx_cb);
        pending = data.data();
        rx_channel = channel;
        managed.rx_cb(managed.cb_arg, INSTANCE, channel, pending, data.size());
        EXPECT_EQ(nullptr, pending);
    }
};

Driver* driver;
}  // namespace

extern "C" {
int ipcsShmInit(const IPCS_SHM_INSTANCES_CFG_TYPE* config)
{
    driver->config = config;
    return 0;
}

void ipcsShmFree(void)
{
    ++driver->frees;
}

int ipcsShmIsRemoteReady(uint8_t instance)
{
    EXPECT_EQ(INSTANCE, instance);
    return driver->ready ? 0 : -EAGAIN;
}

void* ipcsShmAcquireBuf(uint8_t instance, int channel, size_t length)
{
    EXPECT_EQ(INSTANCE, instance);
    EXPECT_EQ(CHANNEL, channel);
    ++driver->acquisitions;
    if (driver->exhausted || length == 0 || length > driver->capacity())
        return nullptr;
    driver->tx.assign(length, 0xCC);
    return driver->tx.data();
}

int ipcsShmTx(uint8_t instance, int channel, void* buf, size_t length)
{
    EXPECT_EQ(INSTANCE, instance);
    EXPECT_EQ(CHANNEL, channel);
    EXPECT_EQ(driver->tx.data(), buf);
    EXPECT_EQ(driver->tx.size(), length);
    driver->writes.push_back(driver->tx);
    if (driver->synchronous_rx)
        driver->inject(marker);
    return driver->tx_result;
}

int ipcsShmReleaseBuf(uint8_t instance, int channel, const void* buf)
{
    EXPECT_EQ(INSTANCE, instance);
    EXPECT_EQ(driver->rx_channel, channel);
    EXPECT_EQ(driver->pending, buf);
    if (driver->block_release) {
        driver->entered.set_value();
        EXPECT_EQ(std::future_status::ready, driver->resume.get_future().wait_for(Timeout(2000)));
    }
    driver->pending = nullptr;
    ++driver->releases;
    return driver->release_result;
}
}  // extern "C"

namespace {
class IpcsTest : public ::testing::Test {
protected:
    Driver fake;
    IpcsTransport transport;
    ISouthboundTransport& link = transport;

    void SetUp() override
    {
        driver = &fake;
        ASSERT_EQ(Status::ok, link.open());
        ASSERT_NE(nullptr, fake.config);
        const auto& managed = fake.config->shm_cfg[INSTANCE].channels[CHANNEL].ch.managed;
        ASSERT_GT(managed.num_pools, 0);
        ASSERT_NE(nullptr, managed.pools);
    }

    Status send(const Bytes& payload)
    {
        return link.send(payload.data(), payload.size());
    }

    void expect_message(const Bytes& expected)
    {
        Bytes actual(expected.size());
        std::size_t length = 0;
        ASSERT_EQ(Status::ok, link.receive(actual.data(), actual.size(), length, immediate));
        EXPECT_EQ(expected.size(), length);
        EXPECT_EQ(expected, actual);
    }

    Status receive_without_data(Timeout timeout = immediate)
    {
        uint8_t byte = 0xCC;
        std::size_t length = 1;
        const auto status = link.receive(&byte, 1, length, timeout);
        EXPECT_EQ(0u, length);
        EXPECT_EQ(0xCC, byte);
        return status;
    }
};

TEST_F(IpcsTest, NeedsReadyPeerAndDropsQueuedDataOnDisconnect)
{
    fake.ready = false;
    EXPECT_EQ(Status::not_ready, link.wait_ready(immediate));
    EXPECT_EQ(Status::timeout, link.wait_ready(Timeout(3)));
    EXPECT_EQ(Status::not_ready, send(sample));
    EXPECT_EQ(Status::not_ready, receive_without_data());
    EXPECT_TRUE(fake.writes.empty());

    fake.ready = true;
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.inject(sample);
    fake.ready = false;
    EXPECT_EQ(Status::not_ready, receive_without_data());
    fake.ready = true;
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    EXPECT_EQ(Status::timeout, receive_without_data());
}

TEST_F(IpcsTest, PreservesArbitraryBinaryPayloadsAndRepeatedWrites)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    Bytes sequence(257);
    std::iota(sequence.begin(), sequence.end(), 0);
    const std::vector<Bytes> inputs{marker, sample, sample, Bytes(25, 0), sequence};

    testing::internal::CaptureStderr();
    for (const auto& input : inputs) {
        EXPECT_EQ(Status::ok, send(input));
        fake.inject(input);
    }
    for (const auto& input : inputs)
        expect_message(input);
    EXPECT_TRUE(testing::internal::GetCapturedStderr().empty());
    EXPECT_EQ(inputs, fake.writes);
    EXPECT_EQ(inputs.size(), fake.releases);
    EXPECT_EQ(Status::timeout, receive_without_data());
}

TEST_F(IpcsTest, RejectsNullOrEmptyBuffersWithoutConsumingData)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    EXPECT_EQ(Status::invalid_argument, link.send(nullptr, 1));
    EXPECT_EQ(Status::invalid_argument, link.send(sample.data(), 0));
    EXPECT_TRUE(fake.writes.empty());
    EXPECT_EQ(0u, fake.acquisitions);

    fake.inject(sample);
    std::size_t length = 123;
    EXPECT_EQ(Status::invalid_argument, link.receive(nullptr, 1, length, immediate));
    EXPECT_EQ(0u, length);
    uint8_t byte = 0xCC;
    length = 123;
    EXPECT_EQ(Status::invalid_argument, link.receive(&byte, 0, length, immediate));
    EXPECT_EQ(0u, length);
    EXPECT_EQ(0xCC, byte);
    EXPECT_EQ(Status::invalid_argument, receive_without_data(Timeout(-1)));
    expect_message(sample);
}

TEST_F(IpcsTest, ShortReceiveReportsRequiredLengthAndKeepsQueueHead)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    const Bytes first(103, 0x87);
    fake.inject(first);
    fake.inject(sample);
    Bytes buffer(first.size() - 1, 0xCC);
    std::size_t length = 0;
    ASSERT_EQ(Status::buffer_too_small, link.receive(buffer.data(), buffer.size(), length, immediate));
    ASSERT_EQ(first.size(), length);
    EXPECT_EQ(Bytes(buffer.size(), 0xCC), buffer);
    buffer.resize(length);
    ASSERT_EQ(Status::ok, link.receive(buffer.data(), buffer.size(), length, immediate));
    EXPECT_EQ(first.size(), length);
    EXPECT_EQ(first, buffer);
    expect_message(sample);
    EXPECT_EQ(2u, fake.releases);
}

TEST_F(IpcsTest, UsesSelectedPoolLimitForBothDirections)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    const Bytes maximum(fake.capacity(), 0xA5);
    const Bytes excessive(maximum.size() + 1, 0x32);
    EXPECT_EQ(Status::message_too_large, send(excessive));
    EXPECT_EQ(0u, fake.acquisitions);
    EXPECT_EQ(Status::ok, send(maximum));
    ASSERT_EQ(1u, fake.writes.size());
    EXPECT_EQ(maximum, fake.writes.front());

    testing::internal::CaptureStderr();
    fake.inject(excessive);
    EXPECT_EQ(Status::message_too_large, receive_without_data());
    EXPECT_TRUE(testing::internal::GetCapturedStderr().empty());
    fake.inject(maximum);
    expect_message(maximum);
    EXPECT_EQ(2u, fake.releases);
}

TEST_F(IpcsTest, ExhaustedPoolDoesNotSubmitOrRetry)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.exhausted = true;
    EXPECT_EQ(Status::no_buffer, send(sample));
    EXPECT_EQ(1u, fake.acquisitions);
    EXPECT_TRUE(fake.writes.empty());
    fake.exhausted = false;
    EXPECT_EQ(Status::ok, send(marker));
    ASSERT_EQ(1u, fake.writes.size());
    EXPECT_EQ(marker, fake.writes.front());
}

TEST_F(IpcsTest, FailedSubmissionDoesNotReleaseLocalBufferOrRetry)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.tx_result = -ENOMEM;
    EXPECT_EQ(Status::queue_full, send(sample));
    EXPECT_EQ(Status::io_error, send(sample));
    EXPECT_EQ(1u, fake.writes.size());
    EXPECT_EQ(0u, fake.releases);
}

TEST_F(IpcsTest, CopiesInOrderAndAcceptsCallbackInsideSend)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.inject(sample);
    fake.synchronous_rx = true;
    ASSERT_EQ(Status::ok, send(sample));
    EXPECT_EQ(2u, fake.releases);
    expect_message(sample);
    expect_message(marker);
}

TEST_F(IpcsTest, ReturnsBuffersOnUnselectedChannelsWithoutDelivery)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.inject(sample, CHANNEL == 2 ? 1 : 2);
    EXPECT_EQ(Status::timeout, receive_without_data());
    EXPECT_EQ(1u, fake.releases);
}

TEST_F(IpcsTest, OverflowReportsLossAndKeepsFirst64Messages)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    for (uint8_t i = 0; i < 64; ++i)
        fake.inject(Bytes{i});
    fake.inject(sample);
    EXPECT_EQ(Status::queue_full, receive_without_data());
    fake.inject(sample);  // Continued overload cannot starve the oldest message.
    expect_message(Bytes{0});
    EXPECT_EQ(Status::queue_full, receive_without_data());
    for (uint8_t i = 1; i < 64; ++i)
        expect_message(Bytes{i});
    EXPECT_EQ(Status::timeout, receive_without_data());
    EXPECT_EQ(66u, fake.releases);
}

TEST_F(IpcsTest, FailedReleasePreventsDelivery)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.release_result = -EIO;
    fake.inject(sample);
    EXPECT_EQ(Status::io_error, receive_without_data());
    EXPECT_EQ(1u, fake.releases);
}

TEST_F(IpcsTest, RejectsSecondOwnerAndWakesReceiverOnStop)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    IpcsTransport other;
    EXPECT_EQ(Status::invalid_state, other.open());
    EXPECT_EQ(Status::invalid_argument, link.stop(Timeout(-1)));
    auto received = std::async(std::launch::async, [this] {
        return receive_without_data(Timeout(5000));
    });
    EXPECT_EQ(std::future_status::timeout, received.wait_for(Timeout(10)));
    EXPECT_EQ(Status::ok, link.stop(Timeout(1000)));
    EXPECT_EQ(std::future_status::ready, received.wait_for(Timeout(1000)));
    EXPECT_EQ(Status::stopped, received.get());
    EXPECT_EQ(Status::stopped, send(sample));
    EXPECT_EQ(1u, fake.frees.load());
}

TEST_F(IpcsTest, UnknownSubmissionIsNotRetried)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.tx_result = -EIO;
    EXPECT_EQ(Status::submission_unknown, send(sample));
    EXPECT_EQ(Status::io_error, send(sample));
    EXPECT_EQ(1u, fake.writes.size());
    EXPECT_EQ(0u, fake.releases);
}

class StopTest : public IpcsTest, public ::testing::WithParamInterface<int> {};

TEST_P(StopTest, StopCanRetryAfterInFlightCallbackDrains)
{
    fake.release_result = GetParam();
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.block_release = true;
    auto entered = fake.entered.get_future();
    std::thread callback([this] { fake.inject(sample); });
    const auto state = entered.wait_for(Timeout(1000));
    EXPECT_EQ(std::future_status::ready, state);
    if (state == std::future_status::ready) {
        // A reserved RX slot cannot be read until ReleaseBuf has succeeded.
        EXPECT_EQ(Status::timeout, receive_without_data());
        EXPECT_EQ(Status::timeout, link.stop(Timeout(5)));
        EXPECT_EQ(0u, fake.frees.load());
    }
    fake.resume.set_value();
    callback.join();
    const Status result = fake.release_result == 0 ? Status::ok : Status::io_error;
    EXPECT_EQ(result, link.stop(Timeout(1000)));
    EXPECT_EQ(result, link.stop(immediate));
    EXPECT_EQ(1u, fake.frees.load());
    EXPECT_EQ(1u, fake.releases);
}

INSTANTIATE_TEST_SUITE_P(Release, StopTest, ::testing::Values(0, -EIO));
}  // namespace

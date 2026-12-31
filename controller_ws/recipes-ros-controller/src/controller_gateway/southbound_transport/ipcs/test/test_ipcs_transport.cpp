#include "controller_gateway/ipcs_transport.hpp"

extern "C" {
#include <ipc-shm.h>
}

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <future>
#include <thread>
#include <vector>

namespace {
using namespace controller::southbound;
using Bytes = std::vector<uint8_t>;

const Timeout immediate(0);
const CommandFrame park{{0x7B, 0, 0, 0, 0, 0, 0, 0, 0, 0x7B, 0x7D}};
const Bytes chassis{0x7B, 0, 0, 0xC8, 0, 0, 0, 0, 0, 0, 0, 0,
                    0x40, 0, 0, 0, 0, 0, 0, 0, 0x5D, 0xC0, 0x6E, 0x7D};
const Bytes ranges{0xFA, 1, 0xF4, 3, 0xE8, 5, 0xDC, 7, 0xD0, 9, 0xC4,
                   0x0B, 0xB8, 0, 0, 0, 0, 0x94, 0xFC};
const Bytes charge{0x7C, 5, 0xDC, 4, 1, 1, 0xA1, 0x7F};

// Only replace the C driver calls. Inject through the callbacks registered by the EB config.
struct Driver {
    const IPCS_SHM_INSTANCES_CFG_TYPE* config = nullptr;
    bool ready = true;
    bool exhausted = false;
    bool synchronous_rx = false;
    int tx_result = 0;
    int release_result = 0;
    CommandFrame tx{};
    std::vector<CommandFrame> writes;
    void* pending = nullptr;
    int rx_channel = 0;
    unsigned releases = 0;
    std::atomic<unsigned> frees{0};
    bool block_release = false;
    std::promise<void> entered;
    std::promise<void> resume;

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
    EXPECT_EQ(driver->tx.size(), length);
    return driver->exhausted ? nullptr : driver->tx.data();
}

int ipcsShmTx(uint8_t instance, int channel, void* buf, size_t length)
{
    EXPECT_EQ(INSTANCE, instance);
    EXPECT_EQ(CHANNEL, channel);
    EXPECT_EQ(driver->tx.data(), buf);
    EXPECT_EQ(driver->tx.size(), length);
    driver->writes.push_back(driver->tx);
    if (driver->synchronous_rx)
        driver->inject(charge);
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
    }

    void expect_frame(const Bytes& expected)
    {
        FeedbackFrame frame;
        ASSERT_EQ(Status::ok, link.receive(frame, immediate));
        ASSERT_EQ(expected.size(), frame.length);
        EXPECT_TRUE(std::equal(expected.begin(), expected.end(), frame.bytes.begin()));
    }
};

TEST_F(IpcsTest, NeedsReadyPeerAndDropsQueuedDataOnDisconnect)
{
    fake.ready = false;
    FeedbackFrame frame;
    EXPECT_EQ(Status::not_ready, link.wait_ready(immediate));
    EXPECT_EQ(Status::timeout, link.wait_ready(Timeout(3)));
    EXPECT_EQ(Status::not_ready, link.send(CommandKind::velocity, park));
    EXPECT_EQ(Status::not_ready, link.receive(frame, immediate));
    EXPECT_TRUE(fake.writes.empty());

    fake.ready = true;
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.inject(chassis);
    fake.ready = false;
    EXPECT_EQ(Status::not_ready, link.receive(frame, immediate));
    fake.ready = true;
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    EXPECT_EQ(Status::timeout, link.receive(frame, immediate));
}

TEST_F(IpcsTest, PreservesEveryWriteIncludingHistoricalTailsAndExit)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    struct Input {
        CommandKind kind;
        CommandFrame bytes;
    };
    const Input inputs[] = {
        {CommandKind::velocity, {{0x7B, 0, 0, 0, 0xFA, 0, 0, 0, 0, 0x81, 0x7D}}},
        {CommandKind::arm, {{0xAA, 1, 0xF4, 0, 0, 0, 0, 0, 0x5F, 0xBB, 0xA5}}},
        {CommandKind::rgb, {{0x7B, 4, 1, 10, 20, 30, 0, 0, 0, 0x7E, 0x7D}}},
        {CommandKind::lift, {{0x7B, 5, 0, 1, 0x2C, 0, 0, 0, 0, 0x53, 0x7D}}},
        {CommandKind::security, {{0x7B, 0, 0xB1, 0, 0, 0, 0, 0, 0, 0xCA, 0}}},
        {CommandKind::velocity, {{0x7B, 0, 1, 0, 0, 0, 0, 0, 0, 0x7A, 0x7D}}},
        {CommandKind::recharge, {{0x7B, 1, 0xA0, 0, 0, 0, 0, 0, 0, 0xDA, 0x7D}}},
        {CommandKind::velocity, park},
        {CommandKind::velocity, park},
        {CommandKind::arm, {{0xAA, 0, 0, 6, 0x22, 1, 0x87, 0, 8, 0xBB, 0x7D}}}
    };
    std::vector<CommandFrame> expected;
    for (const auto& input : inputs) {
        ASSERT_EQ(Status::ok, link.send(input.kind, input.bytes));
        expected.push_back(input.bytes);
    }
    EXPECT_EQ(expected, fake.writes);
}

TEST_F(IpcsTest, RejectsWrongTypeOrChecksumAndReportsExhaustion)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    CommandFrame corrupt = park;
    corrupt[9] ^= 1;
    EXPECT_EQ(Status::invalid_frame, link.send(CommandKind::velocity, corrupt));
    EXPECT_EQ(Status::invalid_frame, link.send(CommandKind::lift, park));
    fake.exhausted = true;
    EXPECT_EQ(Status::no_buffer, link.send(CommandKind::velocity, park));
    EXPECT_TRUE(fake.writes.empty());
}

TEST_F(IpcsTest, FailedSubmissionDoesNotReleaseLocalBufferOrRetry)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.tx_result = -ENOMEM;
    EXPECT_EQ(Status::queue_full, link.send(CommandKind::velocity, park));
    EXPECT_EQ(Status::io_error, link.send(CommandKind::velocity, park));
    EXPECT_EQ(1u, fake.writes.size());
    EXPECT_EQ(0u, fake.releases);
}

TEST_F(IpcsTest, CopiesFeedbackInOrderAndAcceptsCallbackInsideSend)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.inject(chassis);
    fake.inject(ranges);
    fake.synchronous_rx = true;
    ASSERT_EQ(Status::ok, link.send(CommandKind::velocity, park));
    EXPECT_EQ(3u, fake.releases);
    expect_frame(chassis);
    expect_frame(ranges);
    expect_frame(charge);
}

TEST_F(IpcsTest, ReturnsBuffersEvenForOtherChannelsOrInvalidFeedback)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    FeedbackFrame frame;
    frame.length = 17;
    fake.inject(chassis, CHANNEL == 2 ? 1 : 2);
    EXPECT_EQ(Status::timeout, link.receive(frame, immediate));
    for (Bytes invalid : {charge, ranges, chassis}) {
        invalid[invalid.size() - 2] ^= 1;
        fake.inject(invalid);
        EXPECT_EQ(Status::invalid_frame, link.receive(frame, immediate));
    }
    testing::internal::CaptureStderr();
    fake.inject(Bytes{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                      16, 17, 18, 19, 20, 21, 22, 23, 0xFF});
    EXPECT_EQ("Invalid feedback frame len=25 hex=00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D "
              "0E 0F 10 11 12 13 14 15 16 17 FF\n", testing::internal::GetCapturedStderr());
    EXPECT_EQ(Status::invalid_frame, link.receive(frame, immediate));
    EXPECT_EQ(17u, frame.length);
    EXPECT_EQ(5u, fake.releases);
}

TEST_F(IpcsTest, OverflowReportsLossAndKeepsFirst64Frames)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.inject(chassis);
    for (int i = 1; i < 64; ++i)
        fake.inject(ranges);
    fake.inject(charge);
    FeedbackFrame frame;
    EXPECT_EQ(Status::queue_full, link.receive(frame, immediate));
    fake.inject(charge);  // Continued overload cannot starve the oldest frame.
    expect_frame(chassis);
    EXPECT_EQ(Status::queue_full, link.receive(frame, immediate));
    for (int i = 1; i < 64; ++i)
        expect_frame(ranges);
    EXPECT_EQ(Status::timeout, link.receive(frame, immediate));
    EXPECT_EQ(66u, fake.releases);
}

TEST_F(IpcsTest, FailedReleasePreventsDelivery)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.release_result = -EIO;
    fake.inject(chassis);
    FeedbackFrame frame;
    EXPECT_EQ(Status::io_error, link.receive(frame, immediate));
    EXPECT_EQ(1u, fake.releases);
}

TEST_F(IpcsTest, RejectsSecondOwnerAndWakesReceiverOnStop)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    IpcsTransport other;
    EXPECT_EQ(Status::invalid_state, other.open());
    EXPECT_EQ(Status::invalid_argument, link.stop(Timeout(-1)));
    auto received = std::async(std::launch::async, [this] {
        FeedbackFrame frame;
        return link.receive(frame, Timeout(5000));
    });
    EXPECT_EQ(std::future_status::timeout, received.wait_for(Timeout(10)));
    EXPECT_EQ(Status::ok, link.stop(Timeout(1000)));
    EXPECT_EQ(std::future_status::ready, received.wait_for(Timeout(1000)));
    EXPECT_EQ(Status::stopped, received.get());
    EXPECT_EQ(Status::stopped, link.send(CommandKind::velocity, park));
    EXPECT_EQ(1u, fake.frees.load());
}

TEST_F(IpcsTest, UnknownSubmissionIsNotRetried)
{
    ASSERT_EQ(Status::ok, link.wait_ready(immediate));
    fake.tx_result = -EIO;
    EXPECT_EQ(Status::submission_unknown, link.send(CommandKind::velocity, park));
    EXPECT_EQ(Status::io_error, link.send(CommandKind::velocity, park));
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
    std::thread callback([this] { fake.inject(chassis); });
    const auto state = entered.wait_for(Timeout(1000));
    EXPECT_EQ(std::future_status::ready, state);
    if (state == std::future_status::ready) {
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

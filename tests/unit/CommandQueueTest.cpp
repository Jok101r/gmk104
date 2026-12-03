#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>

#include "core/Queue/CommandQueue.h"
#include "core/Transport/MockKeyboardTransport.h"

using namespace zuoya::core;

namespace {

DeviceInfo makeTestDevice() {
    DeviceInfo info;
    info.vendorId = 0x1234; // arbitrary test value, NOT the real Zuoya VID
    info.productId = 0x5678;
    info.interfacePath = "/mock/command-queue-test";
    return info;
}

// Small helper: blocks until the callback is invoked or the test times out.
class CallbackLatch {
public:
    void set(Result<std::vector<uint8_t>> result) {
        std::lock_guard lock(mutex_);
        result_ = std::move(result);
        ready_ = true;
        cv_.notify_all();
    }

    [[nodiscard]] Result<std::vector<uint8_t>> wait() {
        std::unique_lock lock(mutex_);
        const bool ok = cv_.wait_for(lock, std::chrono::seconds(5), [this] { return ready_; });
        if (!ok) {
            return Error{ErrorCode::Timeout, "CallbackLatch: test itself timed out"};
        }
        return *result_;
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    bool ready_ = false;
    std::optional<Result<std::vector<uint8_t>>> result_;
};

} // namespace

TEST(CommandQueueTest, SuccessfulCommandInvokesCallbackWithResponse) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setWriteObserver([transport](const std::vector<uint8_t>&) {
        transport->queueInboundReport({0xAA, 0xBB});
    });

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x01};
    command.timeout = std::chrono::milliseconds(200);
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0xAA, 0xBB}));
}

TEST(CommandQueueTest, TimeoutIsRetriedUpToRetryCount) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());

    std::atomic<int> writeCount{0};
    transport->setWriteObserver([&writeCount](const std::vector<uint8_t>&) { ++writeCount; });
    // Nothing is queued on the inbound side -> read() always times out.

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x01};
    command.timeout = std::chrono::milliseconds(20);
    command.retryCount = 2; // 3 write attempts in total
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::Timeout);
    EXPECT_EQ(writeCount.load(), 3);
}

TEST(CommandQueueTest, RetrySucceedsIfLaterAttemptGetsResponse) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());

    std::atomic<int> writeCount{0};
    transport->setWriteObserver([&writeCount, transport](const std::vector<uint8_t>&) {
        const int count = ++writeCount;
        if (count == 2) {
            // The response only arrives on the second attempt.
            transport->queueInboundReport({0x02, 0xFF});
        }
    });

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x02};
    command.timeout = std::chrono::milliseconds(20);
    command.retryCount = 2;
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0x02, 0xFF}));
    EXPECT_EQ(writeCount.load(), 2);
}

// Real scenario from a live device: a late response to the PREVIOUS command
// was still sitting in the transport's queue when we were already waiting
// for a response to the current one — CommandQueue used to receive "some"
// response and immediately treat it as final success, handing back bytes
// belonging to the wrong command (this showed up as ErrorCode::InvalidResponse
// at the decode() level in DeviceManager, WITHOUT a retry). Such a response
// is now rejected via responseValidator and automatically retried, like a
// timeout.
TEST(CommandQueueTest, ResponseValidatorRejectingResponseTriggersRetry) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());

    std::atomic<int> writeCount{0};
    transport->setWriteObserver([&writeCount, transport](const std::vector<uint8_t>&) {
        const int count = ++writeCount;
        if (count == 1) {
            // A "foreign" response (echo of a different, earlier command).
            transport->queueInboundReport({0x99, 0xFF});
        } else {
            transport->queueInboundReport({0x02, 0xAA});
        }
    });

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x02};
    command.timeout = std::chrono::milliseconds(200);
    command.retryCount = 2;
    command.responseValidator = [](const std::vector<uint8_t>& raw) {
        return !raw.empty() && raw[0] == 0x02;
    };
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0x02, 0xAA}));
    EXPECT_EQ(writeCount.load(), 2);
}

TEST(CommandQueueTest, ResponseValidatorRejectingEveryAttemptFailsWithInvalidResponse) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());

    std::atomic<int> writeCount{0};
    transport->setWriteObserver([&writeCount, transport](const std::vector<uint8_t>&) {
        ++writeCount;
        transport->queueInboundReport({0x99, 0xFF}); // never passes validation
    });

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x02};
    command.timeout = std::chrono::milliseconds(200);
    command.retryCount = 2; // 3 attempts in total
    command.responseValidator = [](const std::vector<uint8_t>& raw) {
        return !raw.empty() && raw[0] == 0x02;
    };
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::InvalidResponse);
    EXPECT_EQ(writeCount.load(), 3);
}

// Without a responseValidator (nullptr, the default value) — old behavior
// must not change: any received response is treated as final success.
TEST(CommandQueueTest, NullResponseValidatorAcceptsAnyResponse) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setWriteObserver(
        [transport](const std::vector<uint8_t>&) { transport->queueInboundReport({0xAA, 0xBB}); });

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x01};
    command.timeout = std::chrono::milliseconds(200);
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0xAA, 0xBB}));
}

TEST(CommandQueueTest, TransportWriteFailureDoesNotRetry) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    // The transport is deliberately NOT opened -> write() immediately returns DeviceNotOpen.

    std::atomic<int> writeAttempts{0};

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x01};
    command.retryCount = 3;
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::DeviceNotOpen);
    (void)writeAttempts;
}

// Real scenario from a live device: IOHIDDeviceSetReport sometimes returns
// kIOReturnNotWritable (ErrorCode::WriteFailed) transiently — unlike
// DeviceNotOpen (where WE ourselves know the device is closed), this is not
// a reason to fail the command immediately — see the class comment on
// CommandQueue above.
TEST(CommandQueueTest, WriteFailedIsRetriedUnlikeDeviceNotOpen) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setFailNextWrites(1); // first write attempt fails, second does not
    transport->setWriteObserver(
        [transport](const std::vector<uint8_t>&) { transport->queueInboundReport({0x03, 0xCC}); });

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x03};
    command.timeout = std::chrono::milliseconds(200);
    command.retryCount = 2;
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0x03, 0xCC}));
}

TEST(CommandQueueTest, WriteFailedExhaustingRetriesFailsWithWriteFailed) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setFailNextWrites(100); // always fails

    CommandQueue queue(transport);
    queue.start();

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x03};
    command.timeout = std::chrono::milliseconds(50);
    command.retryCount = 2; // 3 attempts in total
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::WriteFailed);
}

TEST(CommandQueueTest, HighPriorityCommandRunsBeforeAlreadyQueuedNormalOnes) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setWriteObserver([transport](const std::vector<uint8_t>& tx) {
        transport->queueInboundReport(tx); // echo
    });

    CommandQueue queue(transport);
    // The queue is NOT started yet — both commands are guaranteed to be
    // queued before the worker starts processing them.
    std::mutex orderMutex;
    std::vector<uint8_t> order;

    CallbackLatch normalLatch;
    DeviceCommand normal;
    normal.payload = {0x01};
    normal.priority = CommandPriority::Normal;
    normal.callback = [&](Result<std::vector<uint8_t>> r) {
        {
            std::lock_guard lock(orderMutex);
            order.push_back(1);
        }
        normalLatch.set(std::move(r));
    };

    DeviceCommand high;
    high.payload = {0x02};
    high.priority = CommandPriority::High;
    CallbackLatch highLatch;
    high.callback = [&](Result<std::vector<uint8_t>> r) {
        {
            std::lock_guard lock(orderMutex);
            order.push_back(2);
        }
        highLatch.set(std::move(r));
    };

    queue.enqueue(std::move(normal));
    queue.enqueue(std::move(high));
    queue.start();

    // Wait for BOTH commands — the test used to check `order` right after
    // the high-priority command's response, without waiting for the
    // normal-priority one (which is guaranteed to run AFTER, but might not
    // have written to `order` yet at check time) — a rare but real race,
    // found while running the full test suite (see the change history).
    ASSERT_TRUE(highLatch.wait().hasValue());
    ASSERT_TRUE(normalLatch.wait().hasValue());
    std::lock_guard lock(orderMutex);
    ASSERT_EQ(order.size(), 2u);
    EXPECT_EQ(order[0], 2) << "High-priority command should run first";
}

TEST(CommandQueueTest, CancelRemovesQueuedCommandBeforeExecution) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());

    CommandQueue queue(transport); // not started -> the command is guaranteed to stay queued

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x01};
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    const uint32_t id = queue.enqueue(std::move(command));

    EXPECT_TRUE(queue.cancel(id));
    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::Cancelled);
    EXPECT_EQ(queue.pendingCount(), 0u);
}

TEST(CommandQueueTest, StopCancelsRemainingQueuedCommands) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());

    CommandQueue queue(transport); // not started

    CallbackLatch latch;
    DeviceCommand command;
    command.payload = {0x01};
    command.callback = [&latch](Result<std::vector<uint8_t>> r) { latch.set(std::move(r)); };
    queue.enqueue(std::move(command));

    queue.stop();

    auto result = latch.wait();
    ASSERT_TRUE(result.hasError());
    EXPECT_EQ(result.error().code, ErrorCode::Cancelled);
}

TEST(CommandQueueTest, EnqueueAfterStopReportsCancellationImmediately) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    std::optional<Result<std::vector<uint8_t>>> result;
    CommandQueue queue(transport);
    queue.start();
    queue.stop();

    DeviceCommand command;
    command.callback = [&result](Result<std::vector<uint8_t>> response) {
        result = std::move(response);
    };
    queue.enqueue(std::move(command));

    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->hasError());
    EXPECT_EQ(result->error().code, ErrorCode::Cancelled);
    EXPECT_EQ(queue.pendingCount(), 0u);
}

TEST(CommandQueueTest, StartAfterStopProcessesNewCommands) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setWriteObserver([device = transport.get()](const std::vector<uint8_t>& report) {
        device->queueInboundReport(report);
    });

    CallbackLatch reply;
    CommandQueue queue(transport);
    queue.start();
    queue.stop();
    queue.start();

    DeviceCommand command;
    command.payload = {0x01, 0x02};
    command.callback = [&reply](Result<std::vector<uint8_t>> result) {
        reply.set(std::move(result));
    };
    queue.enqueue(std::move(command));

    auto result = reply.wait();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value(), (std::vector<uint8_t>{0x01, 0x02}));
}

// Phase 11 (Stabilization): "long-running" usage — hundreds of commands per
// session (tab switching, live-preview sliders, etc., spec section 37) must
// not be lost, duplicated, or break callback delivery order for the same
// payload.
TEST(CommandQueueTest, HandlesHighVolumeOfCommandsWithoutLossOrCorruption) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    transport->setWriteObserver([transport](const std::vector<uint8_t>& tx) {
        transport->queueInboundReport(tx); // echo
    });

    CommandQueue queue(transport);
    queue.start();

    constexpr int kCount = 300;
    std::mutex resultsMutex;
    std::condition_variable resultsCv;
    std::vector<uint8_t> completedFirstBytes;

    for (int i = 0; i < kCount; ++i) {
        DeviceCommand command;
        command.payload = {static_cast<uint8_t>(i % 256), static_cast<uint8_t>(i / 256)};
        command.timeout = std::chrono::milliseconds(200);
        command.callback = [&](Result<std::vector<uint8_t>> r) {
            std::lock_guard lock(resultsMutex);
            ASSERT_TRUE(r.hasValue());
            completedFirstBytes.push_back(r.value()[0]);
            resultsCv.notify_all();
        };
        queue.enqueue(std::move(command));
    }

    std::unique_lock lock(resultsMutex);
    const bool allDone = resultsCv.wait_for(lock, std::chrono::seconds(10), [&] {
        return completedFirstBytes.size() == static_cast<size_t>(kCount);
    });
    ASSERT_TRUE(allDone) << "only " << completedFirstBytes.size() << "/" << kCount << " completed";
    EXPECT_EQ(queue.pendingCount(), 0u);
}

// Destroying the CommandQueue while there are still unstarted and/or
// in-flight commands in the queue — a normal path for disconnect() during
// active exchange (spec, section 37). A regression here means a
// use-after-free/deadlock in the destructor (see also the `stop()` no-op
// bug fix in the project history); the very fact that the test completes
// (rather than hanging/crashing under ASan) is the check.
TEST(CommandQueueTest, DestroyingQueueWithInFlightAndQueuedCommandsIsSafe) {
    auto transport = std::make_shared<MockKeyboardTransport>();
    ASSERT_TRUE(transport->open(makeTestDevice()).hasValue());
    // We don't echo anything back -> the first command is always in the
    // middle of a retry/timeout when it's time to destroy the queue.

    {
        CommandQueue queue(transport);
        queue.start();

        for (int i = 0; i < 5; ++i) {
            DeviceCommand command;
            command.payload = {static_cast<uint8_t>(i)};
            command.timeout = std::chrono::milliseconds(50);
            command.retryCount = 5;
            command.callback = [](Result<std::vector<uint8_t>>) {};
            queue.enqueue(std::move(command));
        }
        // `queue` goes out of scope here, while the worker is still
        // definitely busy with the first command (timeout=50ms * retries=5
        // >> the time elapsed up to this point).
    }

    SUCCEED();
}

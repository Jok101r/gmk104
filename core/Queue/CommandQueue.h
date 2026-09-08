#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "core/Error/Result.h"
#include "core/Logging/Logger.h"
#include "core/Transport/IKeyboardTransport.h"

namespace zuoya::core {

// ---------------------------------------------------------------------------
// CommandQueue
//
// The single write point into the HID transport (spec, section 10):
// multiple parts of the app must not write to the device directly and
// concurrently. Runs on a dedicated worker thread — the calling code
// (UI/DeviceManager) is never blocked on HID I/O (spec, section 37).
//
// Does NOT know the meaning of the Zuoya protocol bytes — it operates on
// already-encoded reports (see core/Protocol/KeyboardProtocol.h) and raw
// responses. Encoding/decoding happens outside, at the DeviceManager level.
//
// Retry policy: the ONLY case that fails IMMEDIATELY (no retry) is
// ErrorCode::DeviceNotOpen from transport->write() — the one case where WE
// ourselves know for certain the device is closed/disconnected, and a
// retry definitely won't help. Any OTHER write() error (e.g. WriteFailed
// — a real case observed on live hardware: IOHIDDeviceSetReport returned
// kIOReturnNotWritable right after a burst of previous writes) is
// considered retry-worthy and is retried, same as a read() timeout, up to
// retryCount times. This decision is based on an experimentally confirmed
// fact (see PROTOCOL.md, "Device timing unreliability"): both timeouts
// and isolated write failures on the Zuoya GMK104 are not a sign that a
// command is unsupported, but ordinary, expected timing/bus instability
// of the device.
//
// The same holds for a RESPONSE that arrives but is the wrong one: if
// DeviceCommand::responseValidator is set and it returns false for the
// received bytes, that is also treated as retry-worthy (like a timeout),
// not a final failure — the real cause, found on live hardware: the
// response to the PREVIOUS command sometimes arrives late and catches us
// already waiting for the response to the NEXT one, so we receive a
// syntactically valid but foreign HID report. CommandQueue itself doesn't
// know how to distinguish a "correct" response from a "foreign" one (it
// doesn't know the protocol semantics — see above), so the calling code
// (DeviceManager) passes in a ready-made predicate function.
// ---------------------------------------------------------------------------

enum class CommandPriority : uint8_t {
    Normal = 0,
    High = 1,
};

struct DeviceCommand {
    // 0 -> CommandQueue will generate the id itself; enqueue() always
    // returns the final id (useful for a later cancel()).
    uint32_t id = 0;

    std::vector<uint8_t> payload; // already-encoded HID output report

    std::chrono::milliseconds timeout = std::chrono::milliseconds(800);
    int retryCount = 2; // number of RETRIES after the first attempt (total attempts: retryCount+1)

    CommandPriority priority = CommandPriority::Normal;

    // Optional. If set and it returns false for the raw bytes received
    // from transport->read() — this response is considered NOT to belong
    // to this command (see the class comment above about the retry
    // policy) and the attempt is retried, as on a timeout, instead of
    // being delivered to the callback immediately as the final result.
    // nullptr (default) — accept any response without checking, as
    // before (preserves the old behavior for existing callers).
    std::function<bool(const std::vector<uint8_t>&)> responseValidator;

    // Invoked on the queue's worker thread (NOT on the calling thread) —
    // if the result needs to be delivered to the UI thread, that is the
    // caller's responsibility (e.g. via a Qt signal on the
    // DeviceManager/ViewModel side).
    std::function<void(Result<std::vector<uint8_t>>)> callback;
};

class CommandQueue {
public:
    explicit CommandQueue(std::shared_ptr<IKeyboardTransport> transport,
                           std::shared_ptr<Logger> logger = nullptr);
    ~CommandQueue();

    CommandQueue(const CommandQueue&) = delete;
    CommandQueue& operator=(const CommandQueue&) = delete;

    // Starts the worker thread. Calling it again without a prior stop()
    // has no effect.
    void start();

    // Stops the worker thread and cancels (ErrorCode::Cancelled) all
    // commands that haven't started executing yet. Blocks until the
    // currently in-flight command (if any) finishes.
    void stop();

    [[nodiscard]] bool isRunning() const noexcept;

    // Returns the command's final id (see DeviceCommand::id).
    uint32_t enqueue(DeviceCommand command);

    // Cancels a command if it hasn't started executing yet (not in-flight).
    // Returns true if the command was found in the queue and cancelled.
    bool cancel(uint32_t id);

    // Cancels all commands that haven't started executing yet.
    void cancelAll();

    [[nodiscard]] size_t pendingCount() const;

private:
    void workerLoop();
    [[nodiscard]] bool popNext(DeviceCommand& outCommand);

    std::shared_ptr<IKeyboardTransport> transport_;
    std::shared_ptr<Logger> logger_;

    std::atomic<uint32_t> nextId_{1};
    std::atomic<bool> running_{false};
    std::thread worker_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<DeviceCommand> highPriorityQueue_;
    std::deque<DeviceCommand> normalPriorityQueue_;
    bool stopRequested_ = false;
};

} // namespace zuoya::core

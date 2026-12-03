#include "core/Queue/CommandQueue.h"

#include <sstream>

namespace zuoya::core {

CommandQueue::CommandQueue(std::shared_ptr<IKeyboardTransport> transport,
                            std::shared_ptr<Logger> logger)
    : transport_(std::move(transport)), logger_(std::move(logger)) {}

CommandQueue::~CommandQueue() { stop(); }

void CommandQueue::start() {
    if (running_.exchange(true)) {
        return; // already running
    }
    {
        std::lock_guard lock(mutex_);
        stopRequested_ = false;
    }
    worker_ = std::thread(&CommandQueue::workerLoop, this);
}

void CommandQueue::stop() {
    // IMPORTANT: do not early-return based on whether the queue was running
    // (running_) — enqueue() is allowed even before start() (see
    // CommandQueueTest.CancelRemovesQueuedCommandBeforeExecution), so
    // stop() must cancel any accumulated commands even if start() was
    // never called. An earlier version of this method returned immediately
    // if running_ was already false, which meant commands enqueued before
    // start() were never cancelled by stop() — the bug was found by a unit
    // test (CommandQueueTest.StopCancelsRemainingQueuedCommands).
    running_.store(false);
    {
        std::lock_guard lock(mutex_);
        stopRequested_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    cancelAll();
}

bool CommandQueue::isRunning() const noexcept { return running_.load(); }

uint32_t CommandQueue::enqueue(DeviceCommand command) {
    if (command.id == 0) {
        command.id = nextId_.fetch_add(1);
    }
    const uint32_t id = command.id;
    {
        std::lock_guard lock(mutex_);
        if (!stopRequested_) {
            auto& queue = command.priority == CommandPriority::High ? highPriorityQueue_
                                                                    : normalPriorityQueue_;
            queue.push_back(std::move(command));
            cv_.notify_one();
            return id;
        }
    }
    if (command.callback) {
        command.callback(Error{ErrorCode::Cancelled, "Command queue stopped"});
    }
    return id;
}

bool CommandQueue::cancel(uint32_t id) {
    DeviceCommand cancelled;
    bool found = false;
    {
        std::lock_guard lock(mutex_);
        for (auto* queue : {&highPriorityQueue_, &normalPriorityQueue_}) {
            for (auto it = queue->begin(); it != queue->end(); ++it) {
                if (it->id == id) {
                    cancelled = std::move(*it);
                    queue->erase(it);
                    found = true;
                    break;
                }
            }
            if (found) {
                break;
            }
        }
    }
    if (found && cancelled.callback) {
        cancelled.callback(Error{ErrorCode::Cancelled, "Command cancelled before execution"});
    }
    return found;
}

void CommandQueue::cancelAll() {
    std::deque<DeviceCommand> high;
    std::deque<DeviceCommand> normal;
    {
        std::lock_guard lock(mutex_);
        high.swap(highPriorityQueue_);
        normal.swap(normalPriorityQueue_);
    }
    for (auto* queue : {&high, &normal}) {
        for (auto& command : *queue) {
            if (command.callback) {
                command.callback(Error{ErrorCode::Cancelled, "Command queue stopped/cleared"});
            }
        }
    }
}

size_t CommandQueue::pendingCount() const {
    std::lock_guard lock(mutex_);
    return highPriorityQueue_.size() + normalPriorityQueue_.size();
}

bool CommandQueue::popNext(DeviceCommand& outCommand) {
    std::unique_lock lock(mutex_);
    cv_.wait(lock, [this] {
        return stopRequested_ || !highPriorityQueue_.empty() || !normalPriorityQueue_.empty();
    });

    if (stopRequested_) {
        return false;
    }

    auto& queue = !highPriorityQueue_.empty() ? highPriorityQueue_ : normalPriorityQueue_;
    outCommand = std::move(queue.front());
    queue.pop_front();
    return true;
}

void CommandQueue::workerLoop() {
    DeviceCommand command;
    while (popNext(command)) {
        Result<std::vector<uint8_t>> result = Error{ErrorCode::Unknown, "Command not processed"};

        const int totalAttempts = command.retryCount + 1;
        bool transportFailed = false;

        for (int attempt = 0; attempt < totalAttempts && !transportFailed; ++attempt) {
            bool retryWorthy = false;
            const char* retryReason = "timed out";

            auto writeResult = transport_->write(command.payload);
            if (writeResult.hasError()) {
                result = writeResult.error();
                if (writeResult.error().code == ErrorCode::DeviceNotOpen) {
                    // We ourselves know the device is closed/disconnected —
                    // retrying definitely won't help.
                    transportFailed = true;
                    break;
                }
                // Any other write error (e.g. WriteFailed — a real case
                // observed on live hardware: IOHIDDeviceSetReport returned
                // kIOReturnNotWritable right after a series of prior
                // writes) — this is the same device timing/bus instability
                // as read timeouts (see the class comment on
                // DeviceCommand::responseValidator above) — we retry
                // instead of failing immediately.
                retryWorthy = true;
                retryReason = "write failed";
                if (logger_ && attempt + 1 < totalAttempts) {
                    std::ostringstream oss;
                    oss << "Command " << command.id << " " << retryReason << " (attempt "
                        << (attempt + 1) << "/" << totalAttempts << "), retrying";
                    logger_->warning("CommandQueue", oss.str());
                }
                continue;
            }

            auto readResult = transport_->read(command.timeout);

            if (readResult.hasValue()) {
                if (!command.responseValidator || command.responseValidator(readResult.value())) {
                    result = std::move(readResult).value();
                    break; // success
                }
                // A response was received but failed validation — most
                // likely a stray response (a delayed response to a
                // previous command), see the class comment on
                // DeviceCommand::responseValidator. This is NOT a
                // transport failure — we retry, as with a timeout.
                result = Error{ErrorCode::InvalidResponse,
                                "Response failed validation (likely a stale response to a "
                                "previous command)"};
                retryWorthy = true;
                retryReason = "got a response that didn't validate";
            } else {
                result = readResult.error();
                if (readResult.error().code != ErrorCode::Timeout) {
                    // Any transport error other than a timeout (e.g.
                    // DeviceNotOpen after the device was disconnected) is
                    // also not worth retrying.
                    transportFailed = true;
                    break;
                }
                retryWorthy = true;
            }

            if (retryWorthy && logger_ && attempt + 1 < totalAttempts) {
                std::ostringstream oss;
                oss << "Command " << command.id << " " << retryReason << " (attempt "
                    << (attempt + 1) << "/" << totalAttempts << "), retrying";
                logger_->warning("CommandQueue", oss.str());
            }
        }

        if (command.callback) {
            command.callback(std::move(result));
        }
    }
}

} // namespace zuoya::core

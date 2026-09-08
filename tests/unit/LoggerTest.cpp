#include <gtest/gtest.h>

#include <vector>

#include "core/Logging/Logger.h"

using zuoya::core::ILogSink;
using zuoya::core::LogEntry;
using zuoya::core::Logger;
using zuoya::core::LogLevel;

namespace {

// Test sink that collects all entries in memory — allows verifying
// Logger behavior without touching the filesystem/stdout.
class CapturingSink final : public ILogSink {
public:
    void write(const LogEntry& entry) override { entries.push_back(entry); }
    std::vector<LogEntry> entries;
};

} // namespace

TEST(LoggerTest, RespectsMinLevel) {
    Logger logger;
    auto sink = std::make_unique<CapturingSink>();
    auto* sinkPtr = sink.get();
    logger.addSink(std::move(sink));
    logger.setMinLevel(LogLevel::Warning);

    logger.debug("Test", "should be filtered out");
    logger.info("Test", "should also be filtered out");
    logger.warning("Test", "should appear");
    logger.error("Test", "should appear too");

    ASSERT_EQ(sinkPtr->entries.size(), 2u);
    EXPECT_EQ(sinkPtr->entries[0].level, LogLevel::Warning);
    EXPECT_EQ(sinkPtr->entries[1].level, LogLevel::Error);
}

TEST(LoggerTest, ForwardsCategoryAndMessage) {
    Logger logger;
    auto sink = std::make_unique<CapturingSink>();
    auto* sinkPtr = sink.get();
    logger.addSink(std::move(sink));
    logger.setMinLevel(LogLevel::Trace);

    logger.info("Transport", "device opened");

    ASSERT_EQ(sinkPtr->entries.size(), 1u);
    EXPECT_EQ(sinkPtr->entries[0].category, "Transport");
    EXPECT_EQ(sinkPtr->entries[0].message, "device opened");
    EXPECT_FALSE(sinkPtr->entries[0].timestamp.empty());
}

TEST(LoggerTest, FansOutToMultipleSinks) {
    Logger logger;
    auto sinkA = std::make_unique<CapturingSink>();
    auto sinkB = std::make_unique<CapturingSink>();
    auto* sinkAPtr = sinkA.get();
    auto* sinkBPtr = sinkB.get();

    logger.addSink(std::move(sinkA));
    logger.addSink(std::move(sinkB));
    logger.setMinLevel(LogLevel::Trace);

    logger.critical("Device", "unexpected disconnect");

    EXPECT_EQ(sinkAPtr->entries.size(), 1u);
    EXPECT_EQ(sinkBPtr->entries.size(), 1u);
}

TEST(HexStringTest, FormatsBytesAsSpaceSeparatedHex) {
    const std::vector<uint8_t> data = {0x01, 0x02, 0x10, 0x00};
    EXPECT_EQ(zuoya::core::toHexString(data), "01 02 10 00");
}

TEST(HexStringTest, PadsSingleDigitBytes) {
    const std::vector<uint8_t> data = {0x0a, 0xff};
    EXPECT_EQ(zuoya::core::toHexString(data), "0a ff");
}

TEST(HexStringTest, HandlesEmptyInput) {
    EXPECT_EQ(zuoya::core::toHexString({}), "");
}

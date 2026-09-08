#include <gtest/gtest.h>

#include "core/Error/Result.h"

using zuoya::core::Error;
using zuoya::core::ErrorCode;
using zuoya::core::Result;

TEST(ResultTest, HoldsValueOnSuccess) {
    Result<int> result(42);
    EXPECT_TRUE(result.hasValue());
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(static_cast<bool>(result));
    EXPECT_EQ(result.value(), 42);
}

TEST(ResultTest, HoldsErrorOnFailure) {
    Result<int> result(Error{ErrorCode::Timeout, "no response"});
    EXPECT_FALSE(result.hasValue());
    EXPECT_TRUE(result.hasError());
    EXPECT_FALSE(static_cast<bool>(result));
    EXPECT_EQ(result.error().code, ErrorCode::Timeout);
    EXPECT_EQ(result.error().message, "no response");
}

TEST(ResultTest, ValueOrReturnsFallbackOnError) {
    Result<int> result(Error{ErrorCode::Unknown, ""});
    EXPECT_EQ(result.valueOr(-1), -1);
}

TEST(ResultTest, ValueOrReturnsValueOnSuccess) {
    Result<int> result(7);
    EXPECT_EQ(result.valueOr(-1), 7);
}

TEST(ResultTest, VoidSpecializationSuccess) {
    Result<void> result;
    EXPECT_TRUE(result.hasValue());
    EXPECT_TRUE(static_cast<bool>(result));
}

TEST(ResultTest, VoidSpecializationError) {
    Result<void> result(Error{ErrorCode::WriteFailed, "usb error"});
    EXPECT_FALSE(result.hasValue());
    EXPECT_EQ(result.error().code, ErrorCode::WriteFailed);
}

TEST(ResultTest, ErrorToLogStringIncludesMessage) {
    Error err{ErrorCode::ChecksumMismatch, "expected 0xAB got 0xAC"};
    EXPECT_EQ(err.toLogString(), "ChecksumMismatch: expected 0xAB got 0xAC");
}

TEST(ResultTest, ErrorToLogStringWithoutMessage) {
    Error err{ErrorCode::Cancelled, ""};
    EXPECT_EQ(err.toLogString(), "Cancelled");
}

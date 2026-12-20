#include "ProfessionLoginRetry.h"
#include <gtest/gtest.h>

using namespace ProfessionServices;

TEST(ProfessionLoginRetry, TransientReadsBackOffWithoutReplacingSessionIdentity)
{
    LoginRetry retry{42};
    ASSERT_TRUE(retry.RetryRead());
    EXPECT_EQ(retry.DelayMs, 1000u);
    retry.Advance(999);
    EXPECT_EQ(retry.DelayMs, 1u);
    retry.Advance(500);
    EXPECT_EQ(retry.DelayMs, 0u);
    ASSERT_TRUE(retry.RetryRead());
    EXPECT_EQ(retry.DelayMs, 2000u);
    EXPECT_EQ(retry.Epoch, 42u);
}

TEST(ProfessionLoginRetry, FiveFailedAttemptsExhaustTheLoginCandidate)
{
    LoginRetry retry{42};
    for (unsigned attempt = 1; attempt < 5; ++attempt)
        EXPECT_TRUE(retry.RetryRead());
    EXPECT_FALSE(retry.RetryRead());
    LoginRetry nextSession{43};
    EXPECT_EQ(nextSession.Failures, 0u);
    EXPECT_EQ(nextSession.DelayMs, 0u);
}

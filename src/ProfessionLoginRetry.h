/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PROFESSION_SERVICES_LOGIN_RETRY_H
#define PROFESSION_SERVICES_LOGIN_RETRY_H
#include <cstdint>

namespace ProfessionServices
{
// Only pre-mutation reads may request another attempt. The caller revalidates the session epoch each time.
struct LoginRetry
{
    std::uint64_t Epoch = 0;
    std::uint32_t DelayMs = 0;
    unsigned Failures = 0;

    void Advance(std::uint32_t diff) { DelayMs = diff >= DelayMs ? 0 : DelayMs - diff; }
    bool RetryRead()
    {
        if (++Failures >= 5)
            return false;
        DelayMs = 1000u << (Failures - 1);
        return true;
    }
};
} // namespace ProfessionServices
#endif

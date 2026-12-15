/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PROFESSION_SERVICES_EXECUTION_H
#define PROFESSION_SERVICES_EXECUTION_H
#include <string>

namespace ProfessionServices
{
enum class CommitResult
{
    Committed,
    Rejected,
    Unknown
};
struct ExecutionResult
{
    std::string State;
    std::string Error;
};
class ExecutionPort
{
  public:
    virtual ~ExecutionPort() = default;
    virtual bool Capture() = 0;
    virtual std::string Apply() = 0;
    virtual bool Verify() = 0;
    virtual CommitResult Commit() = 0;
    virtual bool Restore() = 0;
    virtual void Quarantine() = 0;
};
inline ExecutionResult Execute(ExecutionPort& port)
{
    if (!port.Capture())
        return {"rejected", "SNAPSHOT_FAILED"};

    auto error = port.Apply();
    if (error.empty() && !port.Verify())
        error = "POSTCONDITION_FAILED";

    if (!error.empty())
    {
        if (port.Restore())
            return {"failed", error};

        port.Quarantine();
        return {"reconciling", "ROLLBACK_UNPROVEN"};
    }
    auto const commit = port.Commit();
    if (commit == CommitResult::Committed)
        return {"completed", {}};

    if (commit == CommitResult::Rejected && port.Restore())
        return {"failed", "CHARACTER_COMMIT_FAILED"};

    port.Quarantine();
    return {"reconciling", "COMMIT_OUTCOME_UNCERTAIN"};
}
} // namespace ProfessionServices
#endif

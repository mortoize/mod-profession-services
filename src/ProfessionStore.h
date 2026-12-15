/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PROFESSION_SERVICES_STORE_H
#define PROFESSION_SERVICES_STORE_H
#include "DatabaseEnv.h"
#include "ModuleDatabasePool.h"
#include "ProfessionPolicy.h"

#include <memory>
#include <optional>

namespace ProfessionServices
{
enum Statement : uint32
{
    Health,
    RecoverEvents,
    FindRequest,
    FindJob,
    FindActive,
    QueueJob,
    UpdateJob,
    AddEvent,
    RecoverJobs,
    LoadExclusions,
    AddExclusion,
    CharacterByName,
    CharacterByGuid,
    CharacterSkills,
    CharacterSpells,
    UpsertSkill,
    UpsertSpell,
    DeleteSpell,
    DeleteAchievement,
    InsertAchievement,
    DeleteCriteria,
    InsertCriteria,
    UpdateTitles,
    StatementCount
};
class StoreConnection final : public MySQLConnection
{
  public:
    explicit StoreConnection(MySQLConnectionInfo& info) : MySQLConnection(info) {}
    void DoPrepareStatements() override;
};
class StorePool final : public ModuleDatabasePool
{
  public:
    PreparedStatement<StoreConnection>* Statement(uint32 index)
    {
        return new PreparedStatement<StoreConnection>(index, GetPreparedStatementParamCount(index));
    }

  protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& info) override { return new StoreConnection(info); }
};
using StoreTransaction = std::shared_ptr<Transaction<StoreConnection>>;
struct Job
{
    uint64 Id = 0;
    uint32 Realm = 0;
    std::string Actor;
    uint32 ActorAccount = 0;
    std::string RequestId;
    std::string Payload;
    std::string Command;
    uint32 Guid = 0;
    uint32 Account = 0;
    uint64 Birth = 0;
    uint16 SkillId = 0;
    std::string CatalogHash;
    std::string PlanHash;
    std::string State;
    std::string Receipt;
};
class Store
{
  public:
    StorePool Pool;
    bool Open(std::string const& connection);
    bool Healthy();
    std::optional<Job> Request(uint32 realm, std::string const& actor, std::string const& id, bool& available);
    std::optional<Job> Active(uint32 realm, uint32 guid, bool& available);
    bool Queue(Job const& job);
    bool State(Job const& job, std::string const& state, std::string const& receipt, bool rollbackProven = false);
    void AppendState(StoreTransaction const& tx, Job const& job, std::string const& state, std::string const& receipt);
    bool Commit(StoreTransaction const& tx);
    std::optional<Character> Snapshot(std::string const& target, bool& available);
};
} // namespace ProfessionServices
#endif

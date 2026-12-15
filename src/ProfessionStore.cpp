/*
 * Profession Services, Copyright (C) Mortoize.
 * Character serialization statements follow AzerothCore's GPL-2.0-or-later schema.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ProfessionStore.h"

#include "Config.h"
#include "MySQLPreparedStatement.h"
#include "QueryResult.h"
#include "SpellMgr.h"
#include "Transaction.h"
#include "World.h"

#include <charconv>

namespace ProfessionServices
{
namespace
{
std::string const JobColumns = "j.id,j.realm_id,j.actor,j.actor_account,j.request_id,j.payload,j.command_text,"
                               "j.guid,j.account_id,j.birth,j.skill,j.catalog_hash,j.plan_hash,j.state,j.receipt";
std::string const CharacterColumns = "c.guid,c.account,c.level,c.race,c.class,UNIX_TIMESTAMP(c.creation_date)";
Job Decode(Field* f)
{
    Job j;
    j.Id = f[0].Get<uint64>();
    j.Realm = f[1].Get<uint32>();
    j.Actor = f[2].Get<std::string>();
    j.ActorAccount = f[3].Get<uint32>();
    j.RequestId = f[4].Get<std::string>();
    j.Payload = f[5].Get<std::string>();
    j.Command = f[6].Get<std::string>();
    j.Guid = f[7].Get<uint32>();
    j.Account = f[8].Get<uint32>();
    j.Birth = f[9].Get<uint64>();
    j.SkillId = f[10].Get<uint16>();
    j.CatalogHash = f[11].Get<std::string>();
    j.PlanHash = f[12].Get<std::string>();
    j.State = f[13].Get<std::string>();
    j.Receipt = f[14].Get<std::string>();
    return j;
}
} // namespace

void StoreConnection::DoPrepareStatements()
{
    if (!m_reconnecting)
        m_stmts.resize(StatementCount);

    PrepareStatement(Health, "SELECT version FROM profession_service_schema WHERE id=1", CONNECTION_BOTH);
    PrepareStatement(
        FindRequest,
        "SELECT " + JobColumns +
            " FROM (SELECT 1) a LEFT JOIN profession_service_jobs j ON j.realm_id=? AND j.actor=? AND j.request_id=?",
        CONNECTION_BOTH);
    PrepareStatement(
        FindJob, "SELECT " + JobColumns + " FROM (SELECT 1) a LEFT JOIN profession_service_jobs j ON j.id=? FOR UPDATE",
        CONNECTION_BOTH);
    PrepareStatement(FindActive,
                     "SELECT " + JobColumns +
                         " FROM (SELECT 1) a LEFT JOIN profession_service_jobs j ON j.realm_id=? AND j.active_target=?",
                     CONNECTION_BOTH);
    PrepareStatement(
        QueueJob,
        "INSERT INTO profession_service_jobs "
        "(realm_id,actor,actor_account,request_id,payload,command_text,guid,account_id,birth,skill,catalog_hash,plan_"
        "hash,state,active_target,receipt) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,'queued',?,?)",
        CONNECTION_BOTH);
    PrepareStatement(
        UpdateJob,
        "UPDATE profession_service_jobs SET state=?,receipt=?,active_target=IF(?=1,NULL,guid) WHERE id=? AND state=?",
        CONNECTION_BOTH);
    PrepareStatement(AddEvent, "INSERT INTO profession_service_events (job_id,state,details) VALUES (?,?,?)",
                     CONNECTION_BOTH);
    PrepareStatement(RecoverJobs,
                     "UPDATE profession_service_jobs SET state='queued',receipt=JSON_SET(receipt,'$.status','queued',"
                     "'$.errorCode','RECOVERED_BEFORE_COMMIT') WHERE state='applying' AND realm_id=?",
                     CONNECTION_BOTH);
    PrepareStatement(RecoverEvents,
                     "INSERT INTO profession_service_events (job_id,state,details) SELECT id,'queued',"
                     "'RECOVERED_BEFORE_COMMIT' FROM profession_service_jobs WHERE state='applying' AND realm_id=?",
                     CONNECTION_BOTH);
    PrepareStatement(LoadExclusions,
                     "SELECT e.guid,e.birth,e.achievement FROM (SELECT 1) a LEFT JOIN "
                     "profession_service_achievement_exclusions e ON e.realm_id=?",
                     CONNECTION_BOTH);
    PrepareStatement(AddExclusion,
                     "INSERT IGNORE INTO profession_service_achievement_exclusions "
                     "(realm_id,guid,birth,achievement,job_id) VALUES (?,?,?,?,?)",
                     CONNECTION_BOTH);
    PrepareStatement(CharacterByName,
                     "SELECT " + CharacterColumns +
                         " FROM (SELECT 1) a LEFT JOIN characters c ON c.name=? AND c.deleteDate IS NULL",
                     CONNECTION_BOTH);
    PrepareStatement(CharacterByGuid,
                     "SELECT " + CharacterColumns +
                         " FROM (SELECT 1) a LEFT JOIN characters c ON c.guid=? AND c.deleteDate IS NULL",
                     CONNECTION_BOTH);
    PrepareStatement(CharacterSkills,
                     "SELECT s.skill,s.value,s.`max` FROM (SELECT 1) a LEFT JOIN character_skills s ON s.guid=?",
                     CONNECTION_BOTH);
    PrepareStatement(CharacterSpells,
                     "SELECT s.spell,s.specMask FROM (SELECT 1) a LEFT JOIN character_spell s ON s.guid=?",
                     CONNECTION_BOTH);
    PrepareStatement(UpsertSkill,
                     "INSERT INTO character_skills (guid,skill,value,`max`) VALUES (?,?,?,?) ON DUPLICATE KEY UPDATE "
                     "value=VALUES(value),`max`=VALUES(`max`)",
                     CONNECTION_BOTH);
    PrepareStatement(UpsertSpell,
                     "INSERT INTO character_spell (guid,spell,specMask) VALUES (?,?,?) ON DUPLICATE KEY UPDATE "
                     "specMask=VALUES(specMask)",
                     CONNECTION_BOTH);
    PrepareStatement(DeleteSpell, "DELETE FROM character_spell WHERE guid=? AND spell=?", CONNECTION_BOTH);
    PrepareStatement(DeleteAchievement, "DELETE FROM character_achievement WHERE guid=? AND achievement=?",
                     CONNECTION_BOTH);
    PrepareStatement(InsertAchievement, "INSERT INTO character_achievement (guid,achievement,date) VALUES (?,?,?)",
                     CONNECTION_BOTH);
    PrepareStatement(DeleteCriteria, "DELETE FROM character_achievement_progress WHERE guid=? AND criteria=?",
                     CONNECTION_BOTH);
    PrepareStatement(InsertCriteria,
                     "INSERT INTO character_achievement_progress (guid,criteria,counter,date) VALUES (?,?,?,?)",
                     CONNECTION_BOTH);
    PrepareStatement(UpdateTitles, "UPDATE characters SET knownTitles=? WHERE guid=?", CONNECTION_BOTH);
}

bool Store::Open(std::string const& connection)
{
    Pool.SetConnectionInfo(connection, 0, 1);
    return !Pool.Open() && Pool.PrepareStatements() && Healthy();
}

bool Store::Healthy()
{
    auto result = Pool.Query(Pool.Statement(Health));
    return result && result->Fetch()[0].Get<uint32>() == 1;
}

std::optional<Job> Store::Request(uint32 realm, std::string const& actor, std::string const& id, bool& available)
{
    auto* s = Pool.Statement(FindRequest);
    s->SetData(0, realm);
    s->SetData(1, actor);
    s->SetData(2, id);
    auto result = Pool.Query(s);
    available = bool(result);
    return result && !result->Fetch()[0].IsNull() ? std::optional<Job>(Decode(result->Fetch())) : std::nullopt;
}

std::optional<Job> Store::Active(uint32 realm, uint32 guid, bool& available)
{
    auto* s = Pool.Statement(FindActive);
    s->SetData(0, realm);
    s->SetData(1, guid);
    auto result = Pool.Query(s);
    available = bool(result);
    return result && !result->Fetch()[0].IsNull() ? std::optional<Job>(Decode(result->Fetch())) : std::nullopt;
}

bool Store::Commit(StoreTransaction const& tx)
{
    return Pool.AsyncCommitTransaction(tx).m_future.get();
}

bool Store::Queue(Job const& j)
{
    auto tx = std::make_shared<Transaction<StoreConnection>>();
    auto* s = Pool.Statement(QueueJob);
    s->SetData(0, j.Realm);
    s->SetData(1, j.Actor);
    s->SetData(2, j.ActorAccount);
    s->SetData(3, j.RequestId);
    s->SetData(4, j.Payload);
    s->SetData(5, j.Command);
    s->SetData(6, j.Guid);
    s->SetData(7, j.Account);
    s->SetData(8, j.Birth);
    s->SetData(9, j.SkillId);
    s->SetData(10, j.CatalogHash);
    s->SetData(11, j.PlanHash);
    s->SetData(12, j.Guid);
    s->SetData(13, j.Receipt);
    tx->Append(s);
    return Commit(tx);
}

void Store::AppendState(StoreTransaction const& tx, Job const& job, std::string const& state,
                        std::string const& receipt)
{
    auto* s = Pool.Statement(UpdateJob);
    s->SetData(0, state);
    s->SetData(1, receipt);
    bool const terminal = state == "completed" || state == "no_changes" || state == "cancelled" ||
                          state == "rejected" || state == "failed";
    s->SetData(2, uint8(terminal));
    s->SetData(3, job.Id);
    s->SetData(4, job.State);
    tx->Append(s);
    s = Pool.Statement(AddEvent);
    s->SetData(0, job.Id);
    s->SetData(1, state);
    s->SetData(2, receipt);
    tx->Append(s);
}

bool Store::State(Job const& job, std::string const& state, std::string const& receipt, bool rollbackProven)
{
    if (job.State != state && !Transition(job.State, state, rollbackProven))
        return false;
    auto tx = std::make_shared<Transaction<StoreConnection>>();
    AppendState(tx, job, state, receipt);
    return Commit(tx);
}

std::optional<Character> Store::Snapshot(std::string const& target, bool& available)
{
    uint32 guid = 0;
    auto parsed = std::from_chars(target.data(), target.data() + target.size(), guid);
    bool const numeric = parsed.ec == std::errc{} && parsed.ptr == target.data() + target.size() && guid;
    auto* s = Pool.Statement(numeric ? CharacterByGuid : CharacterByName);
    if (numeric)
        s->SetData(0, guid);
    else
        s->SetData(0, target);

    auto result = Pool.Query(s);
    available = bool(result);
    if (!result || result->Fetch()[0].IsNull())
        return std::nullopt;

    auto* f = result->Fetch();
    Character c;
    c.Guid = f[0].Get<uint32>();
    c.Account = f[1].Get<uint32>();
    c.Level = f[2].Get<uint8>();
    auto race = f[3].Get<uint8>();
    auto cls = f[4].Get<uint8>();
    c.Birth = f[5].Get<uint64>();
    if (!race || race > 32 || !cls || cls > 11 || cls == 10)
        return std::nullopt;

    c.RaceMask = 1u << (race - 1);
    c.ClassMask = 1u << (cls - 1);
    c.Faction = (race == 1 || race == 3 || race == 4 || race == 7 || race == 11) ? 0 : 1;
    c.Human = Eligibility::OfflineCandidate;
    s = Pool.Statement(CharacterSkills);
    s->SetData(0, c.Guid);
    auto rows = Pool.Query(s);
    if (!rows)
    {
        available = false;
        return std::nullopt;
    }
    if (rows)
        do
        {
            auto* row = rows->Fetch();
            if (row[0].IsNull())
                continue;
            auto skill = row[0].Get<uint16>();
            auto maximum = row[2].Get<uint16>();
            if (ProfessionKeys().contains(skill))
                c.Skills[skill] = {row[1].Get<uint16>(), maximum,
                                   uint16(maximum <= 300   ? maximum / 75
                                          : maximum == 375 ? 5
                                          : maximum == 450 ? 6
                                                           : 0)};
        } while (rows->NextRow());

    s = Pool.Statement(CharacterSpells);
    s->SetData(0, c.Guid);
    rows = Pool.Query(s);
    if (!rows)
    {
        available = false;
        return std::nullopt;
    }
    if (rows)
        do
        {
            auto* row = rows->Fetch();
            if (!row[0].IsNull() && row[1].Get<uint8>())
                c.Spells.insert(row[0].Get<uint32>());
        } while (rows->NextRow());

    uint32 primary = 0;
    for (auto const& [skill, value] : c.Skills)
        if (IsPrimaryProfessionSkill(skill) && value.Value)
            ++primary;

    uint32 const limit = sWorld->getIntConfig(CONFIG_MAX_PRIMARY_TRADE_SKILL);
    c.FreePrimarySlots = primary >= limit ? 0 : limit - primary;
    return c;
}
} // namespace ProfessionServices

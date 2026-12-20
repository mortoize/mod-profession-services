/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ProfessionStore.h"
#include "DBCStores.h"
#include "NativeWorldFixture.h"
#include "QueryResult.h"
#include "Transaction.h"
#include "World.h"
#include <chrono>
#include <cstdlib>
#include <gtest/gtest.h>
#include <thread>

namespace
{
using namespace ProfessionServices;
class ProfessionStoreIntegration : public testing::Test
{
  protected:
    ProfessionNativeWorldFixture World;
    Store Db;
    void SetUp() override
    {
        auto const* connection = std::getenv("PROFESSION_TEST_DB");
        ASSERT_NE(connection, nullptr) << "Requires a dedicated disposable database";
        ASSERT_TRUE(std::string_view(connection).ends_with(";profession_services_test"));
        if (!sSkillLineStore.GetNumRows())
        {
            auto const* data = std::getenv("PROFESSION_TEST_DATA");
            ASSERT_NE(data, nullptr);
            ASSERT_TRUE(sSkillLineStore.Load((std::string(data) + "dbc/SkillLine.dbc").c_str()));
        }
        ASSERT_TRUE(Db.Open(connection));
        Db.Pool.DirectExecute("DELETE FROM profession_service_events");
        Db.Pool.DirectExecute("DELETE FROM profession_service_jobs");
        Db.Pool.DirectExecute("DELETE FROM character_skills");
        Db.Pool.DirectExecute("DELETE FROM character_spell");
        Db.Pool.DirectExecute("DELETE FROM character_achievement");
        Db.Pool.DirectExecute("DELETE FROM character_achievement_progress");
        Db.Pool.DirectExecute("DELETE FROM profession_service_achievement_exclusions");
        Db.Pool.DirectExecute("DELETE FROM characters");
    }
    Job Queue(uint32 realm = 1, std::string id = "request-a", uint32 guid = 12)
    {
        Job j;
        j.Realm = realm;
        j.Actor = "account:7";
        j.ActorAccount = 7;
        j.RequestId = id;
        j.Payload = "boost|Testchar|202|all";
        j.Command = "frozen";
        j.Guid = guid;
        j.Account = 9;
        j.Birth = 100;
        j.SkillId = 202;
        j.CatalogHash = std::string(64, 'a');
        j.PlanHash = std::string(64, 'b');
        j.Receipt = "{}";
        j.State = "queued";
        EXPECT_TRUE(Db.Queue(j));
        bool available = false;
        auto saved = Db.Request(realm, j.Actor, id, available);
        EXPECT_TRUE(available);
        EXPECT_TRUE(saved.has_value());
        return saved.value_or(j);
    }
    std::shared_ptr<Transaction<StoreConnection>> Completion(Job const& j)
    {
        auto tx = std::make_shared<Transaction<StoreConnection>>();
        auto* statement = Db.Pool.Statement(UpsertSkill);
        statement->SetData(0, j.Guid);
        statement->SetData(1, uint16(202));
        statement->SetData(2, uint16(450));
        statement->SetData(3, uint16(450));
        tx->Append(statement);
        statement = Db.Pool.Statement(UpsertSpell);
        statement->SetData(0, j.Guid);
        statement->SetData(1, uint32(4036));
        statement->SetData(2, uint8(3));
        tx->Append(statement);
        Db.AppendState(tx, j, "completed", "{\"status\":\"completed\"}");
        return tx;
    }
    void Applying(Job& j)
    {
        ASSERT_TRUE(Db.State(j, "applying", "{}"));
        j.State = "applying";
    }
};
TEST_F(ProfessionStoreIntegration, RequestIdentityIsDurableActorAndRealmScoped)
{
    auto j = Queue();
    bool available = false;
    auto saved = Db.Request(1, j.Actor, j.RequestId, available);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->Id, j.Id);
    EXPECT_EQ(saved->Payload, j.Payload);
    EXPECT_EQ(saved->Birth, 100u);
    EXPECT_FALSE(Db.Request(2, j.Actor, j.RequestId, available));
    EXPECT_TRUE(available);
    EXPECT_FALSE(Db.Request(1, "account:8", j.RequestId, available));
    EXPECT_TRUE(available);
    auto duplicate = j;
    duplicate.Guid = 13;
    EXPECT_FALSE(Db.Queue(duplicate));
}

TEST_F(ProfessionStoreIntegration, KeepAlivePreservesAnIdleModuleConnection)
{
    auto before = Db.Pool.Query("SELECT CONNECTION_ID()");
    ASSERT_TRUE(before);
    auto const connection = before->Fetch()[0].Get<uint64>();
    Db.Pool.DirectExecute("SET SESSION wait_timeout=1");
    for (unsigned ping = 0; ping < 10; ++ping)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        Db.Pool.KeepAlive();
    }
    auto after = Db.Pool.Query("SELECT CONNECTION_ID()");
    ASSERT_TRUE(after);
    EXPECT_EQ(after->Fetch()[0].Get<uint64>(), connection);
    EXPECT_TRUE(Db.Healthy());
}

TEST_F(ProfessionStoreIntegration, ReadReconnectsAfterServerIdleTimeout)
{
    auto before = Db.Pool.Query("SELECT CONNECTION_ID()");
    ASSERT_TRUE(before);
    auto const connection = before->Fetch()[0].Get<uint64>();
    Db.Pool.DirectExecute("SET SESSION wait_timeout=1");
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));
    ASSERT_TRUE(Db.Healthy());
    auto after = Db.Pool.Query("SELECT CONNECTION_ID()");
    ASSERT_TRUE(after);
    EXPECT_NE(after->Fetch()[0].Get<uint64>(), connection);
}
TEST_F(ProfessionStoreIntegration, ActiveTargetIsExclusiveUntilDurableCancellation)
{
    auto j = Queue();
    auto other = j;
    other.RequestId = "request-b";
    EXPECT_FALSE(Db.Queue(other));
    ASSERT_TRUE(Db.State(j, "cancelled", "{\"status\":\"cancelled\"}"));
    EXPECT_TRUE(Db.Queue(other));
    bool available = false;
    auto active = Db.Active(1, j.Guid, available);
    ASSERT_TRUE(active);
    EXPECT_EQ(active->RequestId, "request-b");
}
TEST_F(ProfessionStoreIntegration, AtomicSkillSpellAndReceiptSurviveReconnection)
{
    auto j = Queue();
    Applying(j);
    ASSERT_TRUE(Db.Commit(Completion(j)));
    auto const* connection = std::getenv("PROFESSION_TEST_DB");
    Store reopened;
    ASSERT_TRUE(reopened.Open(connection));
    bool available = false;
    auto saved = reopened.Request(1, j.Actor, j.RequestId, available);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->State, "completed");
    EXPECT_EQ(saved->Receipt, "{\"status\":\"completed\"}");
    EXPECT_FALSE(reopened.Active(1, j.Guid, available));
    EXPECT_TRUE(available);
    auto* statement = reopened.Pool.Statement(CharacterSkills);
    statement->SetData(0, j.Guid);
    auto skill = reopened.Pool.Query(statement);
    ASSERT_TRUE(skill);
    ASSERT_FALSE(skill->Fetch()[0].IsNull());
    EXPECT_EQ(skill->Fetch()[1].Get<uint16>(), 450);
    EXPECT_EQ(skill->Fetch()[2].Get<uint16>(), 450);
    statement = reopened.Pool.Statement(CharacterSpells);
    statement->SetData(0, j.Guid);
    auto spells = reopened.Pool.Query(statement);
    ASSERT_TRUE(spells);
    EXPECT_EQ(spells->Fetch()[0].Get<uint32>(), 4036u);
}
TEST_F(ProfessionStoreIntegration, StatementFailureRollsBackSkillSpellAndCompletionMarker)
{
    auto j = Queue();
    Applying(j);
    auto tx = Completion(j);
    auto* duplicate = Db.Pool.Statement(AddExclusion);
    duplicate->SetData(0, uint32(1));
    duplicate->SetData(1, j.Guid);
    duplicate->SetData(2, j.Birth);
    duplicate->SetData(3, uint32(1418));
    duplicate->SetData(4, j.Id);
    tx->Append(duplicate);
    // An intentional duplicate key is a real SQL error after the proposed skill and receipt writes.
    tx->Append("INSERT INTO profession_service_schema (id,version) VALUES (1,1)");
    EXPECT_FALSE(Db.Commit(tx));
    bool available = false;
    auto saved = Db.Request(1, j.Actor, j.RequestId, available);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->State, "applying");
    auto* statement = Db.Pool.Statement(CharacterSkills);
    statement->SetData(0, j.Guid);
    auto skills = Db.Pool.Query(statement);
    ASSERT_TRUE(skills);
    EXPECT_TRUE(skills->Fetch()[0].IsNull());
    statement = Db.Pool.Statement(CharacterSpells);
    statement->SetData(0, j.Guid);
    auto spells = Db.Pool.Query(statement);
    ASSERT_TRUE(spells);
    EXPECT_TRUE(spells->Fetch()[0].IsNull());
}
TEST_F(ProfessionStoreIntegration, RecoveryIsRealmScopedAndKeepsCommittedRequestsTerminal)
{
    auto a = Queue(1, "a", 12);
    Applying(a);
    auto b = Queue(2, "b", 13);
    Applying(b);
    auto c = Queue(1, "c", 14);
    Applying(c);
    ASSERT_TRUE(Db.Commit(Completion(c)));
    auto tx = std::make_shared<Transaction<StoreConnection>>();
    auto* statement = Db.Pool.Statement(RecoverJobs);
    statement->SetData(0, uint32(1));
    tx->Append(statement);
    ASSERT_TRUE(Db.Commit(tx));
    bool available = false;
    EXPECT_EQ(Db.Request(1, a.Actor, a.RequestId, available)->State, "queued");
    EXPECT_EQ(Db.Request(2, b.Actor, b.RequestId, available)->State, "applying");
    EXPECT_EQ(Db.Request(1, c.Actor, c.RequestId, available)->State, "completed");
}
TEST_F(ProfessionStoreIntegration, OfflineSnapshotUsesPureSkillSlotsAndCreationIdentity)
{
    Db.Pool.DirectExecute(
        "INSERT INTO characters (guid,account,name,race,class,level,taximask,innTriggerId,creation_date) VALUES "
        "(12,9,'Testchar',1,1,80,'',0,FROM_UNIXTIME(100))");
    bool available = false;
    auto c = Db.Snapshot("Testchar", available);
    ASSERT_TRUE(c);
    ASSERT_TRUE(available);
    EXPECT_EQ(c->Birth, 100u);
    EXPECT_EQ(c->FreePrimarySlots, 2u);
    EXPECT_TRUE(c->Skills.empty());
    Db.Pool.DirectExecute("INSERT INTO character_skills VALUES (12,202,449,450),(12,164,1,75),(12,129,450,450)");
    c = Db.Snapshot("12", available);
    ASSERT_TRUE(c);
    EXPECT_EQ(c->Skills.at(202).Value, 449);
    EXPECT_EQ(c->Skills.at(202).Step, 6);
    EXPECT_EQ(c->FreePrimarySlots, 0u);
    EXPECT_EQ(c->Skills.at(129).Value, 450);
}
TEST_F(ProfessionStoreIntegration, AchievementCriteriaTitleAndRealmFirstExclusionShareCompletionTransaction)
{
    Db.Pool.DirectExecute("INSERT INTO characters (guid,account,name,race,class,level,taximask,innTriggerId) VALUES "
                          "(12,9,'Testchar',1,1,80,'',0)");
    auto j = Queue();
    Applying(j);
    auto tx = Completion(j);
    auto* statement = Db.Pool.Statement(InsertAchievement);
    statement->SetData(0, j.Guid);
    statement->SetData(1, uint32(733));
    statement->SetData(2, uint32(100));
    tx->Append(statement);
    statement = Db.Pool.Statement(InsertCriteria);
    statement->SetData(0, j.Guid);
    statement->SetData(1, uint32(1234));
    statement->SetData(2, uint32(450));
    statement->SetData(3, uint32(100));
    tx->Append(statement);
    statement = Db.Pool.Statement(UpdateTitles);
    statement->SetData(0, std::string("0 0 0 0 0 1 "));
    statement->SetData(1, j.Guid);
    tx->Append(statement);
    statement = Db.Pool.Statement(AddExclusion);
    statement->SetData(0, j.Realm);
    statement->SetData(1, j.Guid);
    statement->SetData(2, j.Birth);
    statement->SetData(3, uint32(1418));
    statement->SetData(4, j.Id);
    tx->Append(statement);
    ASSERT_TRUE(Db.Commit(tx));
    auto rows =
        Db.Pool.Query("SELECT a.achievement,p.counter,c.knownTitles FROM characters c JOIN character_achievement a ON "
                      "a.guid=c.guid JOIN character_achievement_progress p ON p.guid=c.guid WHERE c.guid=12");
    ASSERT_TRUE(rows);
    EXPECT_EQ(rows->Fetch()[0].Get<uint32>(), 733u);
    EXPECT_EQ(rows->Fetch()[1].Get<uint32>(), 450u);
    EXPECT_EQ(rows->Fetch()[2].Get<std::string>(), "0 0 0 0 0 1 ");
    statement = Db.Pool.Statement(LoadExclusions);
    statement->SetData(0, j.Realm);
    auto excluded = Db.Pool.Query(statement);
    ASSERT_TRUE(excluded);
    ASSERT_FALSE(excluded->Fetch()[0].IsNull());
    EXPECT_EQ(excluded->Fetch()[0].Get<uint32>(), j.Guid);
    EXPECT_EQ(excluded->Fetch()[1].Get<uint64>(), j.Birth);
    EXPECT_EQ(excluded->Fetch()[2].Get<uint32>(), 1418u);
    bool available = false;
    auto saved = Db.Request(j.Realm, j.Actor, j.RequestId, available);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->State, "completed");
}
} // namespace

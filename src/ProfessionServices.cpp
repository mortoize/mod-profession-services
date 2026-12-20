/*
 * Profession Services, Copyright (C) Mortoize.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "AccountMgr.h"
#include "AchievementMgr.h"
#include "CharacterAdmissionMgr.h"
#include "Chat.h"
#include "CommandScript.h"
#include "Config.h"
#include "DBCStores.h"
#include "DatabaseScript.h"
#include "Log.h"
#include "MySQLPreparedStatement.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerScript.h"
#include "PlayerbotMgr.h"
#include "ProfessionCatalog.h"
#include "ProfessionExecution.h"
#include "ProfessionLoginRetry.h"
#include "ProfessionStore.h"
#include "QueryResult.h"
#include "Realm.h"
#include "ScriptMgr.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Transaction.h"
#include "Util.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldScript.h"
#include "WorldSession.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <sstream>
#include <tuple>

namespace ProfessionServices
{
using namespace Acore::ChatCommands;
namespace
{
constexpr char Version[] = "0.1.2-RC1";
Store Database;
std::map<uint16, Profession> Catalog;
std::string CatalogRevision;
std::string CatalogError;
bool Enabled = false;
bool DatabaseReady = false;
bool CatalogReady = false;
constexpr bool SuppressRealmFirst = true;
uint8 MinimumSecurity = 3;
std::set<std::tuple<uint32, uint64, uint32>> Exclusions;
std::set<uint32> Mutating;
std::set<uint32> RewardVeto;
std::map<uint32, LoginRetry> LoginCandidates;

class BotConnection final : public MySQLConnection
{
  public:
    explicit BotConnection(MySQLConnectionInfo& info) : MySQLConnection(info) {}
    void DoPrepareStatements() override
    {
        if (!m_reconnecting)
            m_stmts.resize(1);

        PrepareStatement(0,
                         "SELECT EXISTS(SELECT 1 FROM playerbots_account_type WHERE account_id=?) OR EXISTS(SELECT 1 "
                         "FROM playerbots_admin_registry WHERE realm_id=? AND guid=? AND account_id=? AND kind IN "
                         "('random','addclass','alt','legacy','unassigned'))",
                         CONNECTION_BOTH);
    }
};
class BotPool final : public ModuleDatabasePool
{
  public:
    bool Ready = false;
    PreparedStatement<BotConnection>* Check()
    {
        return new PreparedStatement<BotConnection>(0, GetPreparedStatementParamCount(0));
    }

  protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& info) override { return new BotConnection(info); }
};
BotPool BotDatabase;

Player* Find(uint32 guid)
{
    return ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(guid));
}

Eligibility Identity(uint32 account, uint32 guid, Player* player)
{
    if (!BotDatabase.Ready)
        return Eligibility::Unknown;

    auto* statement = BotDatabase.Check();
    statement->SetData(0, account);
    statement->SetData(1, realm.Id.Realm);
    statement->SetData(2, guid);
    statement->SetData(3, account);
    auto result = BotDatabase.Query(statement);
    if (!result)
        return Eligibility::Unknown;

    if (result->Fetch()[0].Get<uint8>())
        return Eligibility::Bot;

    if (!player)
        return Eligibility::OfflineCandidate;

    auto* session = player->GetSession();
    if (!session || session->GetSessionOrigin() == SessionOrigin::Unknown)
        return Eligibility::Unknown;

    if (session->GetSessionOrigin() != SessionOrigin::HumanClient || sPlayerbotsMgr.GetLifecycleAI(player))
        return Eligibility::Bot;

    return Eligibility::Human;
}

Character Snapshot(Player* player)
{
    Character value;
    value.Guid = player->GetGUID().GetCounter();
    value.Account = player->GetSession()->GetAccountId();
    value.Birth = player->GetCreationTime().count();
    value.Level = player->GetLevel();
    value.RaceMask = player->getRaceMask();
    value.ClassMask = player->getClassMask();
    value.Faction = player->GetTeamId() == TEAM_ALLIANCE ? 0 : 1;
    value.FreePrimarySlots = player->GetFreePrimaryProfessionPoints();
    value.Human = Identity(value.Account, value.Guid, player);
    for (auto const& [skill, key] : ProfessionKeys())
        if (player->HasSkill(skill))
            value.Skills[skill] = {player->GetPureSkillValue(skill), player->GetPureMaxSkillValue(skill),
                                   player->GetSkillStep(skill)};

    for (auto const& [spell, state] : player->GetSpellMap())
        if (state->State != PLAYERSPELL_REMOVED && state->State != PLAYERSPELL_TEMPORARY && state->specMask)
            value.Spells.insert(spell);

    return value;
}

std::string Ids(std::vector<uint32> const& ids)
{
    std::string value = "[";
    for (auto id : ids)
    {
        if (value.size() > 1)
            value += ',';

        value += std::to_string(id);
    }
    return value + ']';
}

std::string Receipt(Job const& job, std::string const& state, std::string const& error = {}, Plan const* plan = nullptr)
{
    bool const ok = error.empty() && state != "failed" && state != "rejected" && state != "reconciling";
    std::string value =
        "{\"apiVersion\":1,\"moduleVersion\":" + JsonString(Version) + ",\"ok\":" + (ok ? "true" : "false") +
        ",\"jobId\":" + std::to_string(job.Id) + ",\"requestId\":" + JsonString(job.RequestId) +
        ",\"realmId\":" + std::to_string(job.Realm) + ",\"characterGuid\":" + std::to_string(job.Guid) +
        ",\"accountId\":" + std::to_string(job.Account) + ",\"birth\":" + std::to_string(job.Birth) +
        ",\"skillId\":" + std::to_string(job.SkillId) + ",\"status\":" + JsonString(state) +
        ",\"errorCode\":" + JsonString(error) + ",\"planHash\":" + JsonString(job.PlanHash) +
        ",\"catalogRevision\":" + JsonString(job.CatalogHash) +
        ",\"effectsCommitted\":" + ((state == "completed" || state == "no_changes") ? "true" : "false") +
        ",\"unusedProven\":" +
        ((job.Id && (state == "cancelled" || state == "rejected" || state == "failed")) ? "true" : "false");
    if (plan)
    {
        value += ",\"beforeSkill\":" + std::to_string(plan->Before.Value) +
                 ",\"afterSkill\":" + std::to_string(plan->After.Value) +
                 ",\"afterMax\":" + std::to_string(plan->After.Maximum) + ",\"plannedRecipes\":" + Ids(plan->Recipes) +
                 ",\"plannedAbilities\":" + Ids(plan->Utilities) + ",\"plannedRanks\":" + Ids(plan->Ranks) +
                 ",\"plannedSpecializations\":" + Ids(plan->Specializations) + ",\"knownRecipes\":" + Ids(plan->Known) +
                 ",\"excluded\":[";
        bool first = true;
        for (auto const& exclusion : plan->Excluded)
        {
            if (!first)
                value += ',';

            first = false;
            value +=
                "{\"spellId\":" + std::to_string(exclusion.Spell) + ",\"reason\":" + JsonString(exclusion.Reason) + '}';
        }
        value += ']';
    }
    return value + '}';
}

std::string Payload(Request const& r)
{
    return r.Operation + "|" + r.Character + "|" + std::to_string(r.Skill) + "|" + r.Recipes + "|" + r.Specialization +
           "|" + std::to_string(r.ExpectedAccount) + "|" + r.ExpectedPlan;
}

std::string Command(Request const& r, uint32 account)
{
    std::string text = r.Operation + " " + r.Character + " --profession " + std::to_string(r.Skill) + " --recipes " +
                       r.Recipes + " --request-id " + r.RequestId + " --account " + std::to_string(account);
    if (!r.Specialization.empty())
        text += " --specialization " + r.Specialization;

    return text;
}

bool Authorized(CommandExecutionContext const& actor, uint32 target)
{
    return actor.CanUse(MinimumSecurity) && actor.RealmId == realm.Id.Realm &&
           (actor.IsLocalConsole() || actor.AccountId == target ||
            actor.CanModify(AccountMgr::GetSecurity(target, realm.Id.Realm)));
}

std::set<uint32> AchievementScope(uint16 skill)
{
    std::set<uint32> affected;
    std::set<uint32> spells;
    for (auto const& recipe : Catalog.at(skill).Recipes)
        spells.insert(recipe.Spell);

    for (uint32 i = 0; i < sAchievementCriteriaStore.GetNumRows(); ++i)
        if (auto const* criteria = sAchievementCriteriaStore.LookupEntry(i))
            if (((criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_REACH_SKILL_LEVEL ||
                  criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_LEARN_SKILL_LEVEL ||
                  criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_LEARN_SKILL_LINE ||
                  criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_LEARN_SKILLLINE_SPELLS) &&
                 criteria->raw.field3 == skill) ||
                (criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_LEARN_SPELL &&
                 spells.contains(criteria->raw.field3)) ||
                criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_EARN_ACHIEVEMENT_POINTS)
                affected.insert(criteria->referredAchievement);

    bool changed = true;
    while (changed)
    {
        auto size = affected.size();
        for (uint32 i = 0; i < sAchievementCriteriaStore.GetNumRows(); ++i)
            if (auto const* criteria = sAchievementCriteriaStore.LookupEntry(i))
                if (criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_COMPLETE_ACHIEVEMENT &&
                    affected.contains(criteria->complete_achievement.linkedAchievement))
                    affected.insert(criteria->referredAchievement);

        for (uint32 i = 0; i < sAchievementStore.GetNumRows(); ++i)
            if (auto const* achievement = sAchievementStore.LookupEntry(i))
                if (achievement->refAchievement && affected.contains(achievement->refAchievement))
                    affected.insert(achievement->ID);

        changed = size != affected.size();
    }
    return affected;
}

bool RewardsSupported()
{
    for (auto const& [skill, profession] : Catalog)
        for (auto id : AchievementScope(skill))
            if (auto const* achievement = sAchievementStore.LookupEntry(id))
                if (auto const* reward = sAchievementMgr->GetAchievementReward(achievement))
                    if (reward->sender)
                    {
                        CatalogError = "ACHIEVEMENT_MAIL_REQUIRES_REVIEW:" + std::to_string(id);
                        return false;
                    }
    return true;
}

std::vector<uint32> RealmFirst(uint16 skill)
{
    std::vector<uint32> values;
    for (uint32 i = 0; i < sAchievementCriteriaStore.GetNumRows(); ++i)
        if (auto const* criteria = sAchievementCriteriaStore.LookupEntry(i))
            if (criteria->requiredType == ACHIEVEMENT_CRITERIA_TYPE_REACH_SKILL_LEVEL &&
                criteria->reach_skill_level.skillID == skill && criteria->reach_skill_level.skillLevel == 450)
                if (auto const* achievement = sAchievementStore.LookupEntry(criteria->referredAchievement))
                    if (achievement->flags & (ACHIEVEMENT_FLAG_REALM_FIRST_REACH | ACHIEVEMENT_FLAG_REALM_FIRST_KILL))
                        values.push_back(achievement->ID);

    return values;
}

class NativeExecution final : public ExecutionPort
{
  public:
    NativeExecution(Job const& job, Plan const& plan) : _job(job), _plan(plan) {}
    bool Capture() override;
    std::string Apply() override;
    bool Verify() override;
    CommitResult Commit() override;
    bool Restore() override;
    void Quarantine() override;

  private:
    Player* Current() const
    {
        auto* player = Find(_job.Guid);
        return player && player->GetSession() && player->GetSession()->GetSessionEpoch() == _epoch &&
                       player->GetSession()->GetAccountId() == _job.Account &&
                       uint64(player->GetCreationTime().count()) == _job.Birth
                   ? player
                   : nullptr;
    }
    Job _job;
    Plan _plan;
    uint64 _epoch = 0;
    Character _before;
    std::map<uint32, PlayerSpell> _spells;
    SkillStatusMap _skillStates;
    std::array<uint32, PLAYER_CHARACTER_POINTS1 - PLAYER_SKILL_INFO_1_1> _skillFields{};
    std::map<uint16, Skill> _skills;
    std::array<uint32, KNOWN_TITLES_SIZE * 2> _titles{};
    std::optional<AchievementMgr> _achievements;
    std::map<uint32, CriteriaProgress> _criteria;
    std::vector<uint32> _exclusions;
};

bool NativeExecution::Capture()
{
    auto* player = Find(_job.Guid);
    if (!player || !player->GetSession())
        return false;

    _epoch = player->GetSession()->GetSessionEpoch();
    if (!Current())
        return false;

    _before = Snapshot(player);
    if (_before.Human != Eligibility::Human)
        return false;

    for (auto const& [id, spell] : player->GetSpellMap())
        _spells.emplace(id, *spell);

    _skillStates = player->GetSkillStatusMap();
    for (uint16 i = 0; i < _skillFields.size(); ++i)
        _skillFields[i] = player->GetUInt32Value(PLAYER_SKILL_INFO_1_1 + i);
    for (auto const& [id, status] : _skillStates)
        if (status.uState != SKILL_DELETED)
            _skills[id] = {player->GetPureSkillValue(id), player->GetPureMaxSkillValue(id), player->GetSkillStep(id)};

    for (uint16 i = 0; i < _titles.size(); ++i)
        _titles[i] = player->GetUInt32Value(PLAYER__FIELD_KNOWN_TITLES + i);

    _achievements.emplace(*player->GetAchievementMgr());
    for (uint32 i = 0; i < sAchievementCriteriaStore.GetNumRows(); ++i)
        if (auto const* criteria = sAchievementCriteriaStore.LookupEntry(i))
            if (auto const* value = player->GetAchievementMgr()->GetCriteriaProgress(criteria))
                _criteria.emplace(i, *value);

    Mutating.insert(_job.Guid);
    if (SuppressRealmFirst && _plan.Before.Value < 450 && _plan.After.Value == 450)
        for (auto id : RealmFirst(_job.SkillId))
            if (!player->HasAchieved(id) && Exclusions.insert({_job.Guid, _job.Birth, id}).second)
                _exclusions.push_back(id);

    return true;
}

std::string NativeExecution::Apply()
{
    auto learn = [this](uint32 spell)
    {
        auto* player = Current();
        if (!player)
            return false;

        player->learnSpell(spell);
        player = Current();
        return player && player->HasSpell(spell);
    };
    for (auto spell : _plan.Ranks)
        if (!learn(spell))
            return "RANK_LEARN_VETO";

    auto* player = Current();
    if (!player)
        return "CHARACTER_CHANGED";

    player->SetSkill(_job.SkillId, _plan.After.Step, _plan.After.Value, _plan.After.Maximum);
    for (auto const* list : {&_plan.Specializations, &_plan.Recipes, &_plan.Utilities})
        for (auto spell : *list)
            if (!learn(spell))
                return "SPELL_LEARN_VETO";

    return RewardVeto.contains(_job.Guid) ? "ACHIEVEMENT_REWARD_UNSUPPORTED" : "";
}

bool NativeExecution::Verify()
{
    auto* player = Current();
    if (!player || Snapshot(player).Human != Eligibility::Human || player->GetPureSkillValue(_job.SkillId) != 450 ||
        player->GetPureMaxSkillValue(_job.SkillId) != 450 || player->GetSkillStep(_job.SkillId) != 6)
        return false;

    for (auto const* list : {&_plan.Ranks, &_plan.Specializations, &_plan.Recipes, &_plan.Utilities})
        for (auto spell : *list)
            if (!player->HasSpell(spell))
                return false;

    for (auto spell : _before.Spells)
        if (auto found = player->GetSpellMap().find(spell); found == player->GetSpellMap().end() ||
                                                            found->second->State == PLAYERSPELL_REMOVED ||
                                                            found->second->specMask != _spells.at(spell).specMask)
            return false;

    for (auto const& [skill, value] : _skills)
        if (skill != _job.SkillId &&
            (player->GetPureSkillValue(skill) != value.Value || player->GetPureMaxSkillValue(skill) != value.Maximum))
            return false;

    return player->GetFreePrimaryProfessionPoints() == _before.FreePrimarySlots - uint32(_plan.ConsumesSlot);
}

CommitResult NativeExecution::Commit()
{
    auto* player = Current();
    if (!player)
        return CommitResult::Rejected;

    auto tx = std::make_shared<Transaction<StoreConnection>>();
    bool changed = _plan.Changed();
    auto* statement = Database.Pool.Statement(UpsertSkill);
    statement->SetData(0, _job.Guid);
    statement->SetData(1, _job.SkillId);
    statement->SetData(2, player->GetPureSkillValue(_job.SkillId));
    statement->SetData(3, player->GetPureMaxSkillValue(_job.SkillId));
    tx->Append(statement);
    for (auto const& [id, spell] : player->GetSpellMap())
    {
        auto before = _spells.find(id);
        if (spell->State == PLAYERSPELL_TEMPORARY || spell->State == PLAYERSPELL_REMOVED ||
            (before != _spells.end() && before->second.specMask == spell->specMask &&
             before->second.State != PLAYERSPELL_REMOVED))
            continue;

        statement = Database.Pool.Statement(UpsertSpell);
        changed = true;
        statement->SetData(0, _job.Guid);
        statement->SetData(1, id);
        statement->SetData(2, spell->specMask);
        tx->Append(statement);
    }
    for (auto const& [id, achievement] : player->GetAchievementMgr()->GetCompletedAchievements())
        if (!_achievements->HasAchieved(id))
        {
            changed = true;
            statement = Database.Pool.Statement(DeleteAchievement);
            statement->SetData(0, _job.Guid);
            statement->SetData(1, id);
            tx->Append(statement);
            statement = Database.Pool.Statement(InsertAchievement);
            statement->SetData(0, _job.Guid);
            statement->SetData(1, id);
            statement->SetData(2, uint32(achievement.date));
            tx->Append(statement);
        }
    for (uint32 i = 0; i < sAchievementCriteriaStore.GetNumRows(); ++i)
        if (auto const* criteria = sAchievementCriteriaStore.LookupEntry(i))
            if (auto const* value = player->GetAchievementMgr()->GetCriteriaProgress(criteria))
            {
                auto old = _criteria.find(i);
                if (old != _criteria.end() && old->second.counter == value->counter && old->second.date == value->date)
                    continue;

                statement = Database.Pool.Statement(DeleteCriteria);
                changed = true;
                statement->SetData(0, _job.Guid);
                statement->SetData(1, i);
                tx->Append(statement);
                if (value->counter)
                {
                    statement = Database.Pool.Statement(InsertCriteria);
                    statement->SetData(0, _job.Guid);
                    statement->SetData(1, i);
                    statement->SetData(2, value->counter);
                    statement->SetData(3, uint32(value->date));
                    tx->Append(statement);
                }
            }
    std::ostringstream titles;
    for (uint16 i = 0; i < _titles.size(); ++i)
    {
        changed = changed || player->GetUInt32Value(PLAYER__FIELD_KNOWN_TITLES + i) != _titles[i];
        titles << player->GetUInt32Value(PLAYER__FIELD_KNOWN_TITLES + i) << ' ';
    }

    statement = Database.Pool.Statement(UpdateTitles);
    statement->SetData(0, titles.str());
    statement->SetData(1, _job.Guid);
    tx->Append(statement);
    for (auto id : _exclusions)
    {
        statement = Database.Pool.Statement(AddExclusion);
        statement->SetData(0, _job.Realm);
        statement->SetData(1, _job.Guid);
        statement->SetData(2, _job.Birth);
        statement->SetData(3, id);
        statement->SetData(4, _job.Id);
        tx->Append(statement);
    }
    auto const state = changed ? "completed" : "no_changes";
    auto receipt = Receipt(_job, state, {}, &_plan);
    std::vector<uint32> granted;
    for (auto const& [id, data] : player->GetAchievementMgr()->GetCompletedAchievements())
        if (!_achievements->HasAchieved(id))
            granted.push_back(id);
    std::sort(granted.begin(), granted.end());
    std::vector<uint32> learned;
    for (auto const& [id, spell] : player->GetSpellMap())
        if (spell->State != PLAYERSPELL_REMOVED && spell->State != PLAYERSPELL_TEMPORARY && spell->specMask &&
            !_before.Spells.contains(id))
            learned.push_back(id);
    std::sort(learned.begin(), learned.end());
    receipt.pop_back();
    receipt +=
        ",\"learnedSpells\":" + Ids(learned) + ",\"learnedRecipes\":" + Ids(_plan.Recipes) +
        ",\"learnedAbilities\":" + Ids(_plan.Utilities) + ",\"learnedSpecializations\":" + Ids(_plan.Specializations) +
        ",\"grantedAchievements\":" + Ids(granted) + ",\"suppressedRealmFirstAchievements\":" + Ids(_exclusions) + '}';
    Database.AppendState(tx, _job, state, receipt);
    if (Database.Commit(tx))
        return CommitResult::Committed;

    // FOR UPDATE waits for a lost COMMIT's row lock before determining whether the atomic marker exists.
    statement = Database.Pool.Statement(FindJob);
    statement->SetData(0, _job.Id);
    auto result = Database.Pool.Query(statement);
    if (!result || result->Fetch()[0].IsNull())
        return CommitResult::Unknown;

    auto const actual = result->Fetch()[13].Get<std::string>();
    auto const resolved = ResolveCommit(false, actual == "completed" || actual == "no_changes", actual == "applying");
    return resolved == "completed" ? CommitResult::Committed
           : resolved == "failed"  ? CommitResult::Rejected
                                   : CommitResult::Unknown;
}

bool NativeExecution::Restore()
{
    auto* player = Current();
    if (!player)
        return false;

    std::vector<uint32> added;
    for (auto const& [id, spell] : player->GetSpellMap())
        if (!_spells.contains(id))
            added.push_back(id);

    for (auto id : added)
    {
        player = Current();
        if (!player)
            return false;

        player->removeSpell(id, SPEC_MASK_ALL, false);
    }
    player = Current();
    if (!player)
        return false;

    if (_skills.contains(_job.SkillId))
    {
        auto const& value = _skills.at(_job.SkillId);
        player->SetSkill(_job.SkillId, value.Step, value.Value, value.Maximum);
    }
    else
        player->SetSkill(_job.SkillId, 0, 0, 0);

    for (auto const& [id, before] : _spells)
        if (before.State != PLAYERSPELL_REMOVED && before.specMask)
        {
            player = Current();
            if (!player)
                return false;

            if (auto found = player->GetSpellMap().find(id);
                found == player->GetSpellMap().end() || found->second->State == PLAYERSPELL_REMOVED)
                player->learnSpell(id, before.State == PLAYERSPELL_TEMPORARY);
        }
    player = Current();
    if (!player)
        return false;

    for (auto const& [id, before] : _spells)
        if (auto found = player->GetSpellMap().find(id); found != player->GetSpellMap().end())
            *found->second = before;

    for (uint16 i = 0; i < _skillFields.size(); ++i)
        player->SetUInt32Value(PLAYER_SKILL_INFO_1_1 + i, _skillFields[i]);
    player->GetSkillStatusMap() = _skillStates;
    player->SetFreePrimaryProfessions(_before.FreePrimarySlots);
    for (uint16 i = 0; i < _titles.size(); ++i)
        player->SetUInt32Value(PLAYER__FIELD_KNOWN_TITLES + i, _titles[i]);

    for (auto const& [id, data] : player->GetAchievementMgr()->GetCompletedAchievements())
        if (!_achievements->HasAchieved(id))
        {
            WorldPacket packet(SMSG_ACHIEVEMENT_DELETED, 4);
            packet << uint32(id);
            player->SendDirectMessage(&packet);
        }
    *player->GetAchievementMgr() = *_achievements;
    player->GetAchievementMgr()->SendAllAchievementData();
    for (auto id : _exclusions)
        Exclusions.erase({_job.Guid, _job.Birth, id});

    for (auto const& [skill, value] : _skills)
        if (player->GetPureSkillValue(skill) != value.Value || player->GetPureMaxSkillValue(skill) != value.Maximum ||
            player->GetSkillStep(skill) != value.Step)
            return false;
    auto restored = Snapshot(player);
    return restored.Spells == _before.Spells && restored.FreePrimarySlots == _before.FreePrimarySlots &&
           (!restored.Skills.contains(_job.SkillId)
                ? !_before.Skills.contains(_job.SkillId)
                : _before.Skills.contains(_job.SkillId) &&
                      restored.Skills.at(_job.SkillId).Value == _before.Skills.at(_job.SkillId).Value &&
                      restored.Skills.at(_job.SkillId).Maximum == _before.Skills.at(_job.SkillId).Maximum);
}

void NativeExecution::Quarantine()
{
    // An uncertain login-time write must not be overwritten by the normal logout autosave.
    if (auto* player = Current())
    {
        auto* session = player->GetSession();
        session->LogoutPlayer(false);
    }
    LOG_ERROR("module.professions", "Profession job {} needs reconciliation; login aborted without saving", _job.Id);
}

bool Reference(std::string const& text, std::string& id)
{
    std::istringstream input(text);
    std::string op, key, value;
    input >> op;
    std::set<std::string> seen;
    while (input >> key)
    {
        if ((key != "--request-id" && key != "--format") || !seen.insert(key).second || !(input >> value))
            return false;

        if (key == "--request-id")
            id = value;
        else if (value != "json")
            return false;
    }
    Request check;
    std::string error;
    return !id.empty() && Parse("recipes-all Reference --profession engineering --request-id " + id, check, error);
}

bool Handle(ChatHandler* handler, char const* args)
{
    std::string const text = args ? args : "";
    auto const actor = handler->GetExecutionContext();
    Job empty;
    empty.Realm = realm.Id.Realm;
    auto reply = [&](std::string const& json)
    {
        handler->SendSysMessage(json);
        return true;
    };
    auto fail = [&](char const* code) { return reply(Receipt(empty, "rejected", code)); };
    if (!actor.CanUse(MinimumSecurity) || actor.RealmId != realm.Id.Realm)
        return fail("PERMISSION_DENIED");

    if (text == "capabilities" || text == "capabilities --format json" || text == "catalog" ||
        text == "catalog --format json")
    {
        std::string value =
            "{\"apiVersion\":1,\"moduleVersion\":" + JsonString(Version) +
            ",\"ok\":true,\"realmId\":" + std::to_string(realm.Id.Realm) +
            ",\"enabled\":" + (Enabled ? "true" : "false") +
            ",\"databaseReady\":" + (DatabaseReady ? "true" : "false") +
            ",\"catalogReady\":" + (CatalogReady ? "true" : "false") +
            ",\"execution\":\"next_human_login\",\"targetSkill\":450,\"botsSupported\":false,\"catalogRevision\":" +
            JsonString(CatalogRevision) + ",\"errorCode\":" + JsonString(CatalogError) + ",\"professions\":[";
        bool first = true;
        for (auto const& [skill, profession] : Catalog)
        {
            if (!first)
                value += ',';

            first = false;
            auto trainer =
                std::count_if(profession.Recipes.begin(), profession.Recipes.end(),
                              [](auto const& recipe)
                              {
                                  return std::any_of(recipe.Paths.begin(), recipe.Paths.end(),
                                                     [](auto const& path) { return path.Sources & TrainerSource; });
                              });
            value += "{\"skillId\":" + std::to_string(skill) + ",\"key\":" + JsonString(profession.Key) +
                     ",\"primary\":" + (profession.Primary ? "true" : "false") +
                     ",\"minimumLevel\":" + std::to_string(profession.RequiredLevel) +
                     ",\"trainerEntries\":" + std::to_string(trainer) +
                     ",\"allEntries\":" + std::to_string(profession.Recipes.size()) + ",\"specializations\":[";
            bool specFirst = true;
            for (auto const& specialization : Specializations())
                if (specialization.Skill == skill)
                {
                    if (!specFirst)
                        value += ',';

                    specFirst = false;
                    value += JsonString(specialization.Key);
                }
            value += "]}";
        }
        return reply(value + "]}");
    }
    if (!DatabaseReady)
        return fail("DATABASE_UNAVAILABLE");

    if (text.starts_with("status ") || text.starts_with("cancel "))
    {
        std::string id;
        if (!Reference(text, id))
            return fail("INVALID_REFERENCE");

        bool available = false;
        auto job = Database.Request(realm.Id.Realm, actor.Principal(), id, available);
        if (!available)
            return fail("DATABASE_UNAVAILABLE");

        if (!job)
            return fail("REQUEST_NOT_FOUND");

        if (text.starts_with("cancel ") && job->State == "queued")
        {
            auto receipt = Receipt(*job, "cancelled");
            return Database.State(*job, "cancelled", receipt) ? reply(receipt) : fail("DATABASE_UNAVAILABLE");
        }
        if (text.starts_with("cancel ") && job->State != "cancelled")
            return reply(Receipt(*job, job->State, "CANNOT_CANCEL"));

        if (job->State == "applying" || job->State == "reconciling")
            return reply(Receipt(*job, "reconciling", "INSPECT_COMMIT_RECEIPT"));

        return reply(job->Receipt.empty() || job->Receipt == "{}" ? Receipt(*job, job->State) : job->Receipt);
    }
    Request request;
    std::string error;
    if (!Parse(text, request, error))
        return reply(Receipt(empty, "rejected", error));

    uint32 numeric = 0;
    auto conversion =
        std::from_chars(request.Character.data(), request.Character.data() + request.Character.size(), numeric);
    if (!(conversion.ec == std::errc{} && conversion.ptr == request.Character.data() + request.Character.size()) &&
        !normalizePlayerName(request.Character))
        return fail("INVALID_CHARACTER_NAME");

    empty.RequestId = request.RequestId;
    auto const payload = Payload(request);
    if (!request.Preview)
    {
        bool available = false;
        if (auto existing = Database.Request(realm.Id.Realm, actor.Principal(), request.RequestId, available))
            return SameRequest(existing->Actor, existing->Payload, actor.Principal(), payload)
                       ? reply(existing->Receipt.empty() || existing->Receipt == "{}"
                                   ? Receipt(*existing, existing->State)
                                   : existing->Receipt)
                       : fail("REQUEST_ID_CONFLICT");

        if (!available)
            return fail("DATABASE_UNAVAILABLE");
    }
    if (!Enabled)
        return fail("MODULE_DISABLED");

    if (!CatalogReady || !Catalog.contains(request.Skill))
        return fail("CATALOG_NOT_READY");

    bool available = false;
    auto character = Database.Snapshot(request.Character, available);
    if (!character)
        return fail(available ? "CHARACTER_NOT_FOUND" : "DATABASE_UNAVAILABLE");

    if (auto* player = Find(character->Guid))
        *character = Snapshot(player);
    else
        character->Human = Identity(character->Account, character->Guid, nullptr);

    if (!Authorized(actor, character->Account))
        return fail("TARGET_PERMISSION_DENIED");

    auto plan = BuildPlan(request, *character, Catalog.at(request.Skill));
    empty.Guid = character->Guid;
    empty.Account = character->Account;
    empty.Birth = character->Birth;
    empty.SkillId = request.Skill;
    if (!plan.Error.empty())
        return reply(Receipt(empty, "rejected", plan.Error));

    empty.CatalogHash = CatalogRevision;
    empty.PlanHash = Hash(plan.Canonical(request, *character, CatalogRevision));
    if (!request.ExpectedPlan.empty() && request.ExpectedPlan != empty.PlanHash)
        return reply(Receipt(empty, "rejected", "PLAN_CHANGED"));

    if (request.Preview)
        return reply(Receipt(empty, "preview", {}, &plan));

    std::vector<CharacterAdmissionMgr::Ticket> admission;
    auto& admissionManager = CharacterAdmissionMgr::Instance();
    if (admissionManager.IsActive())
    {
        auto characterTicket = admissionManager.BeginLoad(character->Guid, character->Account);
        auto accountTicket = admissionManager.BeginAccountChange(character->Account);
        if (!characterTicket || !accountTicket)
            return fail("CHARACTER_OFFLINE_OPERATION_BUSY");
        admission.push_back(std::move(characterTicket));
        admission.push_back(std::move(accountTicket));
    }
    if (Database.Active(realm.Id.Realm, character->Guid, available))
        return fail("CHARACTER_JOB_CONFLICT");

    if (!available)
        return fail("DATABASE_UNAVAILABLE");

    empty.Actor = actor.Principal();
    empty.ActorAccount = actor.AccountId;
    empty.Payload = payload;
    empty.Command = Command(request, character->Account);
    empty.State = "queued";
    empty.Receipt = "{}";
    if (!Database.Queue(empty))
        return fail("QUEUE_NOT_CONFIRMED");

    auto queued = Database.Request(realm.Id.Realm, actor.Principal(), request.RequestId, available);
    if (!queued)
        return fail("QUEUE_OUTCOME_UNCERTAIN");

    auto receipt = Receipt(*queued, "queued", {}, &plan);
    Database.State(*queued, "queued", receipt);
    return reply(receipt);
}

bool Process(uint32 guid, uint64 epoch)
{
    auto* player = Find(guid);
    if (!player || !player->GetSession() || player->GetSession()->GetSessionEpoch() != epoch ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::HumanClient)
        return false;

    bool available = false;
    auto job = Database.Active(realm.Id.Realm, guid, available);
    if (!available)
        return true; // Retry only before any job transition or player mutation.
    if (!job || job->State != "queued")
        return false;

    auto reject = [&](std::string const& error) { Database.State(*job, "rejected", Receipt(*job, "rejected", error)); };
    auto character = Snapshot(player);
    if (character.Human == Eligibility::Unknown)
        return true; // The identity read may have failed; recheck the epoch before retrying.
    if (character.Human != Eligibility::Human)
    {
        reject(character.Human == Eligibility::Bot ? "BOT_TARGET" : "IDENTITY_UNAVAILABLE");
        return false;
    }
    if (character.Account != job->Account || character.Birth != job->Birth)
    {
        reject("CHARACTER_IDENTITY_CHANGED");
        return false;
    }
    CommandExecutionContext actor{
        job->ActorAccount ? CommandSource::Soap : CommandSource::Console, job->ActorAccount, realm.Id.Realm,
        job->ActorAccount ? uint8(AccountMgr::GetSecurity(job->ActorAccount, realm.Id.Realm)) : uint8(SEC_CONSOLE)};
    if (!Authorized(actor, character.Account))
    {
        reject("ACTOR_PERMISSION_REVOKED");
        return false;
    }
    Request request;
    std::string error;
    if (!Parse(job->Command, request, error) || !Catalog.contains(job->SkillId) || job->CatalogHash != CatalogRevision)
    {
        reject("FROZEN_CATALOG_CHANGED");
        return false;
    }
    auto plan = BuildPlan(request, character, Catalog.at(job->SkillId));
    if (!plan.Error.empty())
    {
        reject(plan.Error);
        return false;
    }
    if (Hash(plan.Canonical(request, character, CatalogRevision)) != job->PlanHash)
    {
        reject("FROZEN_PLAN_CHANGED");
        return false;
    }
    if (!player->IsAlive() || player->IsInCombat() || player->IsBeingTeleported() || player->GetTransport() ||
        player->IsInFlight() || player->GetTradeData() || player->GetLootGUID() || player->GetSession()->IsLoggingOut())
        return false;

    if (!Database.State(*job, "applying", Receipt(*job, "applying")))
        return false;
    job->State = "applying";

    NativeExecution execution(*job, plan);
    auto result = Execute(execution);
    Mutating.erase(guid);
    RewardVeto.erase(guid);
    if (result.State == "failed" || result.State == "rejected")
        Database.State(*job, result.State, Receipt(*job, result.State, result.Error), true);

    // Unknown commit outcomes keep the original marker; never overwrite a possibly completed transaction.
    if (result.State == "reconciling")
        LOG_ERROR("module.professions", "Profession job {} unresolved: {}", job->Id, result.Error);
    return false;
}

class Commands final : public CommandScript
{
  public:
    Commands() : CommandScript("ProfessionServicesCommands") {}
    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable commands = {
            {"profession", Handle, rbac::RBAC_PERM_COMMAND_LEARN_ALL_RECIPES, Console::Yes}};
        return commands;
    }
};

class Lifecycle final : public WorldScript
{
  public:
    Lifecycle() : WorldScript("ProfessionServicesWorld") {}
    void OnAfterConfigLoad(bool /*reload*/) override
    {
        Enabled = sConfigMgr->GetOption<bool>("ProfessionServices.Enable", false);
        if (!Enabled)
            LoginCandidates.clear();
        auto security = sConfigMgr->GetOption<uint8>("ProfessionServices.MinimumSecurity", 3);
        MinimumSecurity = security >= 2 && security <= 3 ? security : 3;
    }
    void OnStartup() override
    {
        CharacterAdmissionMgr::Instance().RegisterCheck("professions.persistence",
                                                        [](uint32 guid)
                                                        {
                                                            return !DatabaseReady || LoginCandidates.contains(guid)
                                                                       ? Acore::AdmissionFailure::Saving
                                                                       : Acore::AdmissionFailure::None;
                                                        });
        DatabaseReady = Database.Open(sConfigMgr->GetOption<std::string>("CharacterDatabaseInfo", ""));
        if (!DatabaseReady)
        {
            CatalogError = "MODULE_SCHEMA_UNAVAILABLE";
            LOG_ERROR("module.professions", "Profession services unavailable: apply the additive character migration");
            return;
        }
        BotDatabase.SetConnectionInfo(sConfigMgr->GetOption<std::string>("PlayerbotsDatabaseInfo", ""), 0, 1);
        BotDatabase.Ready = !BotDatabase.Open() && BotDatabase.PrepareStatements();
        auto* statement = Database.Pool.Statement(LoadExclusions);
        statement->SetData(0, realm.Id.Realm);
        auto rows = Database.Pool.Query(statement);
        if (!rows)
        {
            DatabaseReady = false;
            CatalogError = "EXCLUSIONS_UNAVAILABLE";
            return;
        }
        do
        {
            auto* fields = rows->Fetch();
            if (!fields[0].IsNull())
                Exclusions.insert({fields[0].Get<uint32>(), fields[1].Get<uint64>(), fields[2].Get<uint32>()});
        } while (rows->NextRow());

        auto tx = std::make_shared<Transaction<StoreConnection>>();
        statement = Database.Pool.Statement(RecoverEvents);
        statement->SetData(0, realm.Id.Realm);
        tx->Append(statement);
        statement = Database.Pool.Statement(RecoverJobs);
        statement->SetData(0, realm.Id.Realm);
        tx->Append(statement);
        if (!Database.Commit(tx))
        {
            DatabaseReady = false;
            CatalogError = "RECOVERY_FAILED";
            return;
        }
        CatalogReady = LoadCatalog(Catalog, CatalogRevision, CatalogError) && RewardsSupported();
        LOG_INFO("module.professions", "Profession services: schema={}, botIdentity={}, catalog={}, revision={}",
                 DatabaseReady, BotDatabase.Ready, CatalogReady, CatalogRevision);
    }
    void OnUpdate(uint32 diff) override
    {
        if (!Enabled || !DatabaseReady || !CatalogReady || LoginCandidates.empty())
            return;

        for (auto& [guid, retry] : LoginCandidates)
            retry.Advance(diff);
        auto next = std::find_if(LoginCandidates.begin(), LoginCandidates.end(),
                                 [](auto const& entry) { return entry.second.DelayMs == 0; });
        if (next == LoginCandidates.end())
            return;
        auto const guid = next->first;
        if (!Process(guid, next->second.Epoch))
            LoginCandidates.erase(next);
        else if (!next->second.RetryRead())
        {
            LOG_ERROR("module.professions", "Profession login reads unavailable after 5 attempts: guid={}, epoch={}",
                      guid, next->second.Epoch);
            LoginCandidates.erase(next);
        }
    }
    void OnShutdown() override
    {
        CharacterAdmissionMgr::Instance().UnregisterCheck("professions.persistence");
        LoginCandidates.clear();
        DatabaseReady = false;
        BotDatabase.Ready = false;
        BotDatabase.Close();
        Database.Pool.Close();
    }
};

class Connections final : public DatabaseScript
{
  public:
    Connections() : DatabaseScript("ProfessionServicesConnections") {}
    void OnModuleDatabasesKeepAlive() override
    {
        if (DatabaseReady)
            Database.Pool.KeepAlive();
        if (BotDatabase.Ready)
            BotDatabase.KeepAlive();
    }
};

class Players final : public PlayerScript
{
  public:
    Players() : PlayerScript("ProfessionServicesPlayer") {}
    void OnPlayerLogin(Player* player) override
    {
        if (Enabled && DatabaseReady && CatalogReady && player->GetSession() &&
            player->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
            LoginCandidates[player->GetGUID().GetCounter()] = LoginRetry{player->GetSession()->GetSessionEpoch()};
    }
    bool OnPlayerBeforeAchievementComplete(Player* player, AchievementEntry const* achievement) override
    {
        auto const guid = player->GetGUID().GetCounter();
        bool const first =
            achievement->flags & (ACHIEVEMENT_FLAG_REALM_FIRST_REACH | ACHIEVEMENT_FLAG_REALM_FIRST_KILL);
        bool const mutating = Mutating.contains(guid);
        auto const* reward = sAchievementMgr->GetAchievementReward(achievement);
        bool const mail = reward && reward->sender;
        if (mutating && mail && !first)
            RewardVeto.insert(guid);
        return AllowAchievement(first, mutating,
                                Exclusions.contains({guid, uint64(player->GetCreationTime().count()), achievement->ID}),
                                mail);
    }
};
} // namespace
} // namespace ProfessionServices

void Addmod_profession_servicesScripts()
{
    new ProfessionServices::Commands();
    new ProfessionServices::Lifecycle();
    new ProfessionServices::Connections();
    new ProfessionServices::Players();
}

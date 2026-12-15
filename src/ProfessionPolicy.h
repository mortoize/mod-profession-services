/*
 * Profession Services, Copyright (C) Mortoize.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef PROFESSION_SERVICES_POLICY_H
#define PROFESSION_SERVICES_POLICY_H

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ProfessionServices
{
enum Source : uint32_t
{
    TrainerSource = 1,
    ItemSource = 2,
    DiscoverySource = 4,
    QuestSource = 8
};
enum class Eligibility
{
    Human,
    OfflineCandidate,
    Bot,
    Unknown
};
struct Request
{
    std::string Operation;
    std::string Character;
    uint16_t Skill = 0;
    std::string Recipes;
    std::string Specialization;
    std::string RequestId;
    uint32_t ExpectedAccount = 0;
    std::string ExpectedPlan;
    bool Preview = false;
};
struct Skill
{
    uint16_t Value = 0;
    uint16_t Maximum = 0;
    uint16_t Step = 0;
};
struct Character
{
    uint32_t Guid = 0;
    uint32_t Account = 0;
    uint64_t Birth = 0;
    uint8_t Level = 0;
    uint32_t RaceMask = 0;
    uint32_t ClassMask = 0;
    int8_t Faction = -1;
    uint32_t FreePrimarySlots = 0;
    Eligibility Human = Eligibility::Unknown;
    std::map<uint16_t, Skill> Skills;
    std::set<uint32_t> Spells;
};
struct Acquisition
{
    uint32_t Sources = 0;
    uint16_t RequiredSkill = 0;
    uint8_t RequiredLevel = 0;
    uint32_t RaceMask = 0;
    uint32_t ClassMask = 0;
    int8_t Faction = -1;
    std::vector<uint32_t> RequiredSpells;
    uint16_t RequiredSkillLine = 0;
    auto operator<=>(Acquisition const&) const = default;
};
struct Recipe
{
    uint32_t Spell = 0;
    uint16_t Skill = 0;
    std::vector<Acquisition> Paths;
    bool Utility = false;
};
struct Profession
{
    uint16_t Skill = 0;
    std::string Key;
    bool Primary = true;
    uint8_t RequiredLevel = 0;
    std::vector<uint32_t> Ranks;
    std::vector<Recipe> Recipes;
};
struct Specialization
{
    uint16_t Skill;
    std::string Key;
    uint32_t Spell;
    uint32_t Parent;
    uint8_t RequiredLevel;
    uint8_t Group;
};
struct Exclusion
{
    uint32_t Spell;
    std::string Reason;
};
struct Plan
{
    std::string Error;
    uint16_t SkillId = 0;
    Skill Before;
    Skill After;
    bool ConsumesSlot = false;
    std::vector<uint32_t> Ranks;
    std::vector<uint32_t> Specializations;
    std::vector<uint32_t> Recipes;
    std::vector<uint32_t> Utilities;
    std::vector<uint32_t> Known;
    std::vector<Exclusion> Excluded;
    bool Changed() const;
    std::string Canonical(Request const& request, Character const& character, std::string_view revision) const;
};
std::map<uint16_t, std::string> const& ProfessionKeys();
std::vector<Specialization> const& Specializations();
bool Parse(std::string_view text, Request& request, std::string& error);
Plan BuildPlan(Request const& request, Character const& character, Profession const& profession);
bool Transition(std::string_view from, std::string_view to, bool rollbackProven = false);
std::string ResolveCommit(bool acknowledged, bool markerConfirmed, bool rollbackProven);
bool SameRequest(std::string_view savedActor, std::string_view savedPayload, std::string_view actor,
                 std::string_view payload);
std::string JsonString(std::string_view text);
bool AllowAchievement(bool realmFirst, bool mutating, bool excluded, bool mailReward);
} // namespace ProfessionServices
#endif

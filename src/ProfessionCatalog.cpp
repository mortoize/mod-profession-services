/*
 * Profession Services, Copyright (C) Mortoize.
 * Native WotLK identifiers and acquisition semantics: AzerothCore Project, GPL-2.0-or-later.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ProfessionCatalog.h"

#include "CryptoHash.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "ItemTemplate.h"
#include "ObjectMgr.h"
#include "QueryResult.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Trainer.h"

#include <algorithm>
#include <array>
#include <limits>
#include <sstream>

namespace ProfessionServices
{
std::string Hash(std::string const& material)
{
    auto digest = Acore::Crypto::SHA256::GetDigestOf(material);
    std::string value;
    char const* digits = "0123456789abcdef";
    for (auto byte : digest)
    {
        value += digits[byte >> 4];
        value += digits[byte & 15];
    }
    return value;
}

namespace
{
std::map<uint16_t, std::array<uint32, 6>> const RankSpells = {
    {129, {3273, 3274, 7924, 10846, 27028, 45542}},    {164, {2018, 3100, 3538, 9785, 29844, 51300}},
    {165, {2108, 3104, 3811, 10662, 32549, 51302}},    {171, {2259, 3101, 3464, 11611, 28596, 51304}},
    {182, {2366, 2368, 3570, 11993, 28695, 50300}},    {185, {2550, 3102, 3413, 18260, 33359, 51296}},
    {186, {2575, 2576, 3564, 10248, 29354, 50310}},    {197, {3908, 3909, 3910, 12180, 26790, 51309}},
    {202, {4036, 4037, 4038, 12656, 30350, 51306}},    {333, {7411, 7412, 7413, 13920, 28029, 51313}},
    {356, {7620, 7731, 7732, 18248, 33095, 51294}},    {393, {8613, 8617, 8618, 10768, 32678, 50305}},
    {755, {25229, 25230, 28894, 28895, 28897, 51311}}, {773, {45357, 45358, 45359, 45360, 45361, 45363}}};

std::vector<uint32> Learned(uint32 id, uint8 depth = 0)
{
    auto const* info = sSpellMgr->GetSpellInfo(id);
    if (!info || depth > 8)
        return {};

    std::vector<uint32> values;
    for (auto const& effect : info->GetEffects())
        if (effect.IsEffect(SPELL_EFFECT_LEARN_SPELL) && effect.TriggerSpell && effect.TriggerSpell != id)
        {
            auto nested = Learned(effect.TriggerSpell, depth + 1);
            values.insert(values.end(), nested.begin(), nested.end());
        }
    if (values.empty() && !info->HasEffect(SPELL_EFFECT_LEARN_SPELL))
        values.push_back(id);

    return values;
}

bool Craft(SpellInfo const* info)
{
    return info &&
           (info->HasEffect(SPELL_EFFECT_CREATE_ITEM) || info->HasEffect(SPELL_EFFECT_CREATE_ITEM_2) ||
            info->HasEffect(SPELL_EFFECT_ENCHANT_ITEM) || info->HasEffect(SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY) ||
            info->HasEffect(SPELL_EFFECT_ENCHANT_ITEM_PRISMATIC));
}

bool Utility(uint32 spell)
{
    static std::set<uint32> const ids = {31252, 43308, 53042, 55534, 59390};
    return ids.contains(spell);
}
} // namespace

bool LoadCatalog(std::map<uint16_t, Profession>& catalog, std::string& revision, std::string& error)
{
    catalog.clear();
    error.clear();
    std::map<uint32, uint8> rankLevels;
    for (auto const& [skill, key] : ProfessionKeys())
    {
        Profession prof;
        prof.Skill = skill;
        prof.Key = key;
        prof.Primary = IsPrimaryProfessionSkill(skill);
        for (auto spell : RankSpells.at(skill))
        {
            auto const* node = sSpellMgr->GetSpellLearnSkill(spell);
            if (!node || node->skill != skill || node->step != prof.Ranks.size() + 1 ||
                node->maxvalue != (prof.Ranks.size() + 1) * 75 || !sSpellMgr->GetSpellInfo(spell))
            {
                error = "RANK_CATALOG_INVALID:" + std::to_string(skill);
                return false;
            }
            prof.Ranks.push_back(spell);
            rankLevels[spell] = 255;
        }
        catalog.emplace(skill, std::move(prof));
    }
    std::map<std::pair<uint16, uint32>, Recipe> recipes;
    auto add = [&](uint32 sourceSpell, Acquisition path)
    {
        for (auto id : Learned(sourceSpell))
        {
            if (rankLevels.contains(id) && (path.Sources & TrainerSource))
                rankLevels[id] = std::min(rankLevels[id], path.RequiredLevel);

            auto const* info = sSpellMgr->GetSpellInfo(id);
            if (!info || (!Craft(info) && !Utility(id)) || !SpellMgr::IsSpellValid(info))
                continue;

            auto bounds = sSpellMgr->GetSkillLineAbilityMapBounds(id);
            for (auto itr = bounds.first; itr != bounds.second; ++itr)
            {
                auto const* ability = itr->second;
                if (!catalog.contains(ability->SkillLine) ||
                    ability->AcquireMethod == SKILL_LINE_ABILITY_LEARNED_ON_SKILL_VALUE ||
                    ability->AcquireMethod == SKILL_LINE_ABILITY_LEARNED_ON_SKILL_LEARN)
                    continue;

                auto constrained = path;
                if (constrained.RaceMask && ability->RaceMask)
                {
                    constrained.RaceMask &= ability->RaceMask;
                    if (!constrained.RaceMask)
                        continue;
                }
                else if (ability->RaceMask)
                    constrained.RaceMask = ability->RaceMask;

                if (constrained.ClassMask && ability->ClassMask)
                {
                    constrained.ClassMask &= ability->ClassMask;
                    if (!constrained.ClassMask)
                        continue;
                }
                else if (ability->ClassMask)
                    constrained.ClassMask = ability->ClassMask;

                for (auto const& required : sSpellMgr->GetSpellsRequiredForSpellBounds(id))
                    constrained.RequiredSpells.push_back(required.second);

                auto& recipe = recipes[{uint16(ability->SkillLine), id}];
                recipe.Spell = id;
                recipe.Skill = ability->SkillLine;
                recipe.Utility = Utility(id);
                recipe.Paths.push_back(std::move(constrained));
            }
        }
    };

    auto trainers = WorldDatabase.Query("SELECT CreatureId FROM creature_default_trainer");
    if (!trainers)
    {
        error = "TRAINER_CATALOG_UNAVAILABLE";
        return false;
    }
    do
    {
        auto const* trainer = sObjectMgr->GetTrainer(trainers->Fetch()[0].Get<uint32>());
        if (!trainer || trainer->GetTrainerType() != Trainer::Type::Tradeskill)
            continue;

        for (auto const& spell : trainer->GetSpells())
        {
            Acquisition path;
            path.Sources = TrainerSource;
            path.RequiredSkill = spell.ReqSkillRank;
            path.RequiredSkillLine = spell.ReqSkillLine;
            path.RequiredLevel = spell.ReqLevel;
            if (trainer->GetTrainerRequirement())
                path.RequiredSpells.push_back(trainer->GetTrainerRequirement());

            for (auto id : spell.ReqAbility)
                if (id)
                    path.RequiredSpells.push_back(id);

            add(spell.SpellId, std::move(path));
        }
    } while (trainers->NextRow());

    // Item presence in an acquisition table is required; item_template alone also contains retired/test recipes.
    std::set<uint32> availableItems;
    auto items = WorldDatabase.Query(
        "SELECT item FROM npc_vendor WHERE item>0 UNION SELECT item FROM creature_loot_template "
        "UNION SELECT item FROM gameobject_loot_template UNION SELECT item FROM reference_loot_template "
        "UNION SELECT item FROM fishing_loot_template UNION SELECT item FROM item_loot_template "
        "UNION SELECT item FROM pickpocketing_loot_template UNION SELECT item FROM skinning_loot_template "
        "UNION SELECT RewardItem1 FROM quest_template UNION SELECT RewardItem2 FROM quest_template "
        "UNION SELECT RewardItem3 FROM quest_template UNION SELECT RewardItem4 FROM quest_template "
        "UNION SELECT RewardChoiceItemID1 FROM quest_template UNION SELECT RewardChoiceItemID2 FROM quest_template "
        "UNION SELECT RewardChoiceItemID3 FROM quest_template UNION SELECT RewardChoiceItemID4 FROM quest_template "
        "UNION SELECT RewardChoiceItemID5 FROM quest_template UNION SELECT RewardChoiceItemID6 FROM quest_template");
    if (!items)
    {
        error = "ITEM_ACQUISITIONS_UNAVAILABLE";
        return false;
    }
    do
    {
        availableItems.insert(items->Fetch()[0].Get<uint32>());
    } while (items->NextRow());
    for (auto const& [id, item] : *sObjectMgr->GetItemTemplateStore())
    {
        if (!availableItems.contains(id))
            continue;

        for (auto const& spell : item.Spells)
        {
            if (spell.SpellId <= 0 || (spell.SpellTrigger != 6 && item.Class != ITEM_CLASS_RECIPE))
                continue;

            Acquisition path;
            path.Sources = ItemSource;
            path.RequiredSkill = item.RequiredSkillRank;
            path.RequiredSkillLine = item.RequiredSkill;
            path.RequiredLevel = std::min(item.RequiredLevel, 255u);
            path.RaceMask = item.AllowableRace;
            path.ClassMask = item.AllowableClass;
            if (item.HasFlag2(ITEM_FLAG2_FACTION_HORDE))
                path.Faction = 1;
            if (item.HasFlag2(ITEM_FLAG2_FACTION_ALLIANCE))
            {
                if (path.Faction == 1)
                    continue;
                path.Faction = 0;
            }
            if (item.RequiredSpell)
                path.RequiredSpells.push_back(item.RequiredSpell);

            add(spell.SpellId, std::move(path));
        }
    }
    auto discoveries = WorldDatabase.Query("SELECT d.spellId,d.reqSkillValue,d.reqSpell FROM (SELECT 1) a LEFT JOIN "
                                           "skill_discovery_template d ON d.chance>0 AND d.reqSpell>=0");
    if (!discoveries)
    {
        error = "DISCOVERY_ACQUISITIONS_UNAVAILABLE";
        return false;
    }
    if (!discoveries->Fetch()[0].IsNull())
        do
        {
            auto* fields = discoveries->Fetch();
            Acquisition path;
            path.Sources = DiscoverySource;
            path.RequiredSkill = fields[1].Get<uint16>();
            if (auto required = fields[2].Get<uint32>())
            {
                auto const* info = sSpellMgr->GetSpellInfo(required);
                if (!info || (info->Mechanic != MECHANIC_DISCOVERY && !info->IsExplicitDiscovery()))
                    continue;
                path.RequiredSpells.push_back(required);
            }
            add(fields[0].Get<uint32>(), std::move(path));
        } while (discoveries->NextRow());

    auto quests =
        WorldDatabase.Query("SELECT "
                            "IF(q.RewardSpell>0,q.RewardSpell,q.RewardDisplaySpell),q.AllowableRaces,IFNULL(x."
                            "AllowableClasses,0),q.MinLevel,"
                            "IFNULL(x.RequiredSkillID,0),IFNULL(x.RequiredSkillPoints,0) FROM "
                            "(SELECT 1) a LEFT JOIN quest_template q ON q.RewardSpell>0 OR q.RewardDisplaySpell>0 LEFT "
                            "JOIN quest_template_addon x ON x.ID=q.ID");
    if (!quests)
    {
        error = "QUEST_ACQUISITIONS_UNAVAILABLE";
        return false;
    }
    if (!quests->Fetch()[0].IsNull())
        do
        {
            auto* fields = quests->Fetch();
            auto const* reward = sSpellMgr->GetSpellInfo(fields[0].Get<uint32>());
            if (!reward || !reward->HasEffect(SPELL_EFFECT_LEARN_SPELL))
                continue;
            Acquisition path;
            path.Sources = QuestSource;
            path.RaceMask = fields[1].Get<uint32>();
            path.ClassMask = fields[2].Get<uint32>();
            path.RequiredLevel = fields[3].Get<uint8>();
            path.RequiredSkillLine = fields[4].Get<uint16>();
            path.RequiredSkill = fields[5].Get<uint16>();
            add(fields[0].Get<uint32>(), std::move(path));
        } while (quests->NextRow());

    std::ostringstream fingerprint;
    for (auto& [skill, prof] : catalog)
    {
        for (auto spell : prof.Ranks)
        {
            if (rankLevels[spell] == 255)
            {
                error = "RANK_TRAINER_MISSING:" + std::to_string(spell);
                return false;
            }
            prof.RequiredLevel = std::max(prof.RequiredLevel, rankLevels[spell]);
        }
        fingerprint << skill << ':' << unsigned(prof.RequiredLevel) << ';';
        for (auto& [key, recipe] : recipes)
            if (key.first == skill)
            {
                for (auto& path : recipe.Paths)
                {
                    std::sort(path.RequiredSpells.begin(), path.RequiredSpells.end());
                    path.RequiredSpells.erase(std::unique(path.RequiredSpells.begin(), path.RequiredSpells.end()),
                                              path.RequiredSpells.end());
                }
                std::sort(recipe.Paths.begin(), recipe.Paths.end());
                recipe.Paths.erase(std::unique(recipe.Paths.begin(), recipe.Paths.end()), recipe.Paths.end());
                fingerprint << recipe.Spell << ':';
                for (auto const& path : recipe.Paths)
                {
                    fingerprint << path.Sources << ',' << path.RequiredSkill << ',' << unsigned(path.RequiredLevel)
                                << ',' << path.RaceMask << ',' << path.ClassMask << ',' << int(path.Faction) << ','
                                << path.RequiredSkillLine;
                    for (auto required : path.RequiredSpells)
                        fingerprint << ',' << required;

                    fingerprint << ';';
                }
                prof.Recipes.push_back(std::move(recipe));
            }
    }
    revision = Hash(fingerprint.str());
    return true;
}
} // namespace ProfessionServices

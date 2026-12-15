/*
 * Profession Services, Copyright (C) Mortoize.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ProfessionPolicy.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <sstream>

namespace ProfessionServices
{
std::map<uint16_t, std::string> const& ProfessionKeys()
{
    static std::map<uint16_t, std::string> const values = {
        {129, "first-aid"}, {164, "blacksmithing"}, {165, "leatherworking"}, {171, "alchemy"},     {182, "herbalism"},
        {185, "cooking"},   {186, "mining"},        {197, "tailoring"},      {202, "engineering"}, {333, "enchanting"},
        {356, "fishing"},   {393, "skinning"},      {755, "jewelcrafting"},  {773, "inscription"}};
    return values;
}

std::vector<Specialization> const& Specializations()
{
    // Native WotLK identities, independent of the character's race.
    static std::vector<Specialization> const values = {
        {202, "gnomish", 20219, 0, 30, 1},       {202, "goblin", 20222, 0, 30, 1},
        {164, "armorsmith", 9788, 0, 40, 1},     {164, "weaponsmith", 9787, 0, 40, 1},
        {164, "swordsmith", 17039, 9787, 50, 2}, {164, "hammersmith", 17040, 9787, 50, 2},
        {164, "axesmith", 17041, 9787, 50, 2},   {165, "dragonscale", 10656, 0, 40, 1},
        {165, "elemental", 10658, 0, 40, 1},     {165, "tribal", 10660, 0, 40, 1},
        {197, "mooncloth", 26798, 0, 60, 1},     {197, "spellfire", 26797, 0, 60, 1},
        {197, "shadoweave", 26801, 0, 60, 1},    {171, "potion", 28675, 0, 68, 1},
        {171, "elixir", 28677, 0, 68, 1},        {171, "transmutation", 28672, 0, 68, 1}};
    return values;
}

namespace
{
bool Number(std::string const& text, uint32_t& number)
{
    auto const result = std::from_chars(text.data(), text.data() + text.size(), number);
    return !text.empty() && result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

std::string PathError(Acquisition const& path, Request const& request, Character const& character,
                      std::set<uint32_t> const& known)
{
    if (request.Recipes == "trainer" && !(path.Sources & TrainerSource))
        return "SOURCE_NOT_SELECTED";

    if (!path.Sources)
        return "SOURCE_UNPROVEN";

    if (path.RaceMask && !(path.RaceMask & character.RaceMask))
        return "RACE_RESTRICTED";

    if (path.ClassMask && !(path.ClassMask & character.ClassMask))
        return "CLASS_RESTRICTED";

    if (path.Faction >= 0 && path.Faction != character.Faction)
        return "FACTION_RESTRICTED";

    if (path.RequiredLevel > character.Level)
        return "LEVEL_TOO_LOW";

    uint16_t availableSkill = 450;
    if (path.RequiredSkillLine && path.RequiredSkillLine != request.Skill)
    {
        auto other = character.Skills.find(path.RequiredSkillLine);
        availableSkill = other == character.Skills.end() ? 0 : other->second.Value;
    }
    if (path.RequiredSkill > availableSkill)
        return "SKILL_TOO_LOW";

    for (auto required : path.RequiredSpells)
        if (!known.contains(required))
        {
            bool const special = std::any_of(Specializations().begin(), Specializations().end(),
                                             [required](auto const& value) { return value.Spell == required; });
            return special ? "SPECIALIZATION_REQUIRED" : "PREREQUISITE_REQUIRED";
        }

    return {};
}
} // namespace

bool Parse(std::string_view text, Request& request, std::string& error)
{
    request = {};
    error.clear();
    auto fail = [&error](char const* code)
    {
        error = code;
        return false;
    };
    if (text.empty() || text.size() > 2048)
        return fail("INVALID_COMMAND");

    for (unsigned char ch : text)
        if (ch < 32 || ch == 127)
            return fail("INVALID_CHARACTER");

    std::istringstream input{std::string(text)};
    input >> request.Operation;
    if (request.Operation == "preview")
    {
        request.Preview = true;
        input >> request.Operation;
    }
    if (request.Operation != "boost" && request.Operation != "recipes-all")
        return fail("INVALID_OPERATION");

    if (!(input >> request.Character) || request.Character.starts_with("--") || request.Character.size() > 48)
        return fail("CHARACTER_REQUIRED");

    std::map<std::string, std::string> options;
    std::set<std::string> const allowed = {"profession", "recipes",   "specialization", "request-id",
                                           "account",    "plan-hash", "format"};
    std::string key, value;
    while (input >> key)
    {
        if (!key.starts_with("--") || !allowed.contains(key.substr(2)))
            return fail("UNKNOWN_OPTION");

        key.erase(0, 2);
        if (options.contains(key))
            return fail("DUPLICATE_OPTION");

        if (!(input >> value) || value.starts_with("--"))
            return fail("OPTION_VALUE_REQUIRED");

        options.emplace(key, value);
    }
    for (auto const& [skill, name] : ProfessionKeys())
        if (options["profession"] == name || options["profession"] == std::to_string(skill))
            request.Skill = skill;

    if (!request.Skill)
        return fail("INVALID_PROFESSION");

    request.Recipes = options["recipes"];
    if (request.Operation == "boost" && request.Recipes.empty())
        return fail("RECIPE_MODE_REQUIRED");

    if (request.Operation == "recipes-all" && request.Recipes.empty())
        request.Recipes = "all";

    if ((request.Recipes != "trainer" && request.Recipes != "all") ||
        (request.Operation == "recipes-all" && request.Recipes != "all"))
        return fail("INVALID_RECIPE_MODE");

    request.Specialization = options["specialization"];
    request.RequestId = options["request-id"];
    if (!request.Preview && request.RequestId.empty())
        return fail("REQUEST_ID_REQUIRED");

    if (request.RequestId.size() > 96)
        return fail("INVALID_REQUEST_ID");

    for (unsigned char ch : request.RequestId)
        if (!std::isalnum(ch) && ch != '-' && ch != '_' && ch != '.' && ch != ':')
            return fail("INVALID_REQUEST_ID");

    if (options.contains("account") &&
        (!Number(options["account"], request.ExpectedAccount) || !request.ExpectedAccount))
        return fail("INVALID_ACCOUNT");

    if (options.contains("format") && options["format"] != "json")
        return fail("INVALID_FORMAT");

    request.ExpectedPlan = options["plan-hash"];
    if (!request.ExpectedPlan.empty() &&
        (request.ExpectedPlan.size() != 64 || !std::all_of(request.ExpectedPlan.begin(), request.ExpectedPlan.end(),
                                                           [](unsigned char ch) { return std::isxdigit(ch); })))
        return fail("INVALID_PLAN_HASH");

    return true;
}

Plan BuildPlan(Request const& request, Character const& character, Profession const& profession)
{
    Plan plan;
    auto fail = [&plan](char const* error)
    {
        plan = {};
        plan.Error = error;
        return plan;
    };
    if (!character.Guid || !character.Account || !character.Birth)
        return fail("IDENTITY_UNAVAILABLE");

    if (character.Human == Eligibility::Bot)
        return fail("BOT_TARGET");

    if (character.Human == Eligibility::Unknown)
        return fail("IDENTITY_UNAVAILABLE");

    if (request.ExpectedAccount && request.ExpectedAccount != character.Account)
        return fail("OWNER_CHANGED");

    if (request.Skill != profession.Skill || !ProfessionKeys().contains(request.Skill))
        return fail("INVALID_PROFESSION");

    if (request.Operation != "boost" && request.Operation != "recipes-all")
        return fail("INVALID_OPERATION");

    if ((request.Recipes != "trainer" && request.Recipes != "all") ||
        (request.Operation == "recipes-all" && request.Recipes != "all"))
        return fail("INVALID_RECIPE_MODE");

    auto const skill = character.Skills.find(request.Skill);
    if (request.Operation == "recipes-all" && skill == character.Skills.end())
        return fail("PROFESSION_NOT_LEARNED");

    if (skill != character.Skills.end())
        plan.Before = skill->second;

    if (skill != character.Skills.end() &&
        (!plan.Before.Value || !plan.Before.Maximum || !plan.Before.Step || plan.Before.Step > 6))
        return fail("INVALID_PROFESSION_STATE");

    if (request.Operation == "recipes-all" && plan.Before.Value != 450)
        return fail("REQUIRES_450");

    if (plan.Before.Value > 450 || plan.Before.Maximum > 450 || plan.Before.Value > plan.Before.Maximum)
        return fail("INVALID_PROFESSION_STATE");

    if (request.Operation == "recipes-all" && (plan.Before.Maximum != 450 || plan.Before.Step != 6))
        return fail("INVALID_PROFESSION_STATE");

    if (character.Level < profession.RequiredLevel)
        return fail("LEVEL_TOO_LOW");

    plan.ConsumesSlot = skill == character.Skills.end() && profession.Primary;
    if (plan.ConsumesSlot && !character.FreePrimarySlots)
        return fail("NO_PROFESSION_SLOT");

    if (profession.Ranks.size() != 6)
        return fail("CATALOG_NOT_READY");

    plan.SkillId = request.Skill;
    plan.After = request.Operation == "boost" ? Skill{450, 450, 6} : plan.Before;
    std::set<uint32_t> known = character.Spells;
    for (auto const& a : Specializations())
        if (a.Skill == request.Skill && known.contains(a.Spell))
        {
            if (a.Parent && !known.contains(a.Parent))
                return fail("INVALID_SPECIALIZATION_STATE");
            for (auto const& b : Specializations())
                if (b.Skill == a.Skill && b.Group == a.Group && b.Spell != a.Spell && known.contains(b.Spell))
                    return fail("INVALID_SPECIALIZATION_STATE");
        }
    if (request.Operation == "boost")
        for (auto rank : profession.Ranks)
            if (known.insert(rank).second)
                plan.Ranks.push_back(rank);

    if (!request.Specialization.empty())
    {
        auto const selected =
            std::find_if(Specializations().begin(), Specializations().end(), [&request](auto const& value)
                         { return value.Skill == request.Skill && value.Key == request.Specialization; });
        if (selected == Specializations().end())
            return fail("INVALID_SPECIALIZATION");

        if (character.Level < selected->RequiredLevel)
            return fail("SPECIALIZATION_LEVEL_TOO_LOW");

        std::vector<uint32_t> choices;
        if (selected->Parent)
            choices.push_back(selected->Parent);

        choices.push_back(selected->Spell);
        for (auto choice : choices)
        {
            auto const target = std::find_if(Specializations().begin(), Specializations().end(),
                                             [choice](auto const& value) { return value.Spell == choice; });
            for (auto const& other : Specializations())
                if (other.Skill == request.Skill && other.Group == target->Group && other.Spell != choice &&
                    known.contains(other.Spell))
                    return fail("SPECIALIZATION_CONFLICT");

            if (known.insert(choice).second)
                plan.Specializations.push_back(choice);
        }
    }
    std::vector<Recipe const*> pending;
    for (auto const& recipe : profession.Recipes)
    {
        if (recipe.Skill != request.Skill || !recipe.Spell)
            return fail("INVALID_CATALOG");

        if (known.contains(recipe.Spell))
            plan.Known.push_back(recipe.Spell);
        else
            pending.push_back(&recipe);
    }
    std::sort(pending.begin(), pending.end(), [](auto const* a, auto const* b) { return a->Spell < b->Spell; });
    bool progress = true;
    while (progress)
    {
        progress = false;
        for (auto itr = pending.begin(); itr != pending.end();)
        {
            auto const& recipe = **itr;
            bool const eligible = std::any_of(recipe.Paths.begin(), recipe.Paths.end(), [&](auto const& path)
                                              { return PathError(path, request, character, known).empty(); });
            if (!eligible)
            {
                ++itr;
                continue;
            }
            if (known.insert(recipe.Spell).second)
                (recipe.Utility ? plan.Utilities : plan.Recipes).push_back(recipe.Spell);

            itr = pending.erase(itr);
            progress = true;
        }
    }
    for (auto const* recipe : pending)
    {
        std::string reason = "SOURCE_UNPROVEN";
        for (auto const& path : recipe->Paths)
        {
            auto candidate = PathError(path, request, character, known);
            if (reason == "SOURCE_UNPROVEN" || reason == "SOURCE_NOT_SELECTED")
                reason = std::move(candidate);
        }
        plan.Excluded.push_back({recipe->Spell, reason});
    }
    return plan;
}

bool Plan::Changed() const
{
    return Before.Value != After.Value || Before.Maximum != After.Maximum || Before.Step != After.Step ||
           !Ranks.empty() || !Specializations.empty() || !Recipes.empty() || !Utilities.empty();
}

std::string Plan::Canonical(Request const& request, Character const& character, std::string_view revision) const
{
    std::ostringstream out;
    out << "profession-plan-v1 " << revision << ' ' << character.Guid << ' ' << character.Account << ' '
        << character.Birth << ' ' << unsigned(character.Level) << ' ' << character.RaceMask << ' '
        << character.ClassMask << ' ' << int(character.Faction) << ' ' << character.FreePrimarySlots << ' '
        << request.Operation << ' ' << request.Skill << ' ' << request.Recipes << ' ' << request.Specialization << ' '
        << Before.Value << ' ' << Before.Maximum << ' ' << Before.Step;
    for (auto spell : character.Spells)
        out << " k" << spell;

    for (auto const* list : {&Ranks, &Specializations, &Recipes, &Utilities})
    {
        out << " /";
        for (auto spell : *list)
            out << ' ' << spell;
    }
    return out.str();
}

bool Transition(std::string_view from, std::string_view to, bool rollbackProven)
{
    if (from == "queued")
        return to == "applying" || to == "cancelled" || to == "rejected";

    if (from == "applying")
        return to == "completed" || to == "no_changes" || to == "reconciling" ||
               (rollbackProven && (to == "queued" || to == "failed"));

    return from == "reconciling" && (to == "completed" || (rollbackProven && to == "failed"));
}

std::string ResolveCommit(bool acknowledged, bool markerConfirmed, bool rollbackProven)
{
    return acknowledged || markerConfirmed ? "completed" : rollbackProven ? "failed" : "reconciling";
}

bool SameRequest(std::string_view savedActor, std::string_view savedPayload, std::string_view actor,
                 std::string_view payload)
{
    return savedActor == actor && savedPayload == payload;
}

std::string JsonString(std::string_view text)
{
    std::string out = "\"";
    char const* digits = "0123456789abcdef";
    for (unsigned char ch : text)
    {
        if (ch == '"' || ch == '\\')
        {
            out += '\\';
            out += char(ch);
        }
        else if (ch == '\n')
            out += "\\n";
        else if (ch < 32)
        {
            out += "\\u00";
            out += digits[ch >> 4];
            out += digits[ch & 15];
        }
        else
            out += char(ch);
    }
    return out + '"';
}
bool AllowAchievement(bool realmFirst, bool mutating, bool excluded, bool mailReward)
{
    return !(realmFirst && (mutating || excluded)) && !(mutating && mailReward);
}
} // namespace ProfessionServices

/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ProfessionCatalog.h"
#include "CreatureData.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "NativeWorldFixture.h"
#include "ObjectMgr.h"
#include "QueryResult.h"
#include "SpellMgr.h"
#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>

namespace
{
using namespace ProfessionServices;
class ProfessionCatalogIntegration : public testing::Test
{
  protected:
    static inline std::map<uint16_t, Profession> Catalog;
    static inline std::string Revision;
    static inline std::optional<ProfessionNativeWorldFixture> World;
    static void SetUpTestSuite()
    {
        World.emplace();
        auto const* connection = std::getenv("PROFESSION_TEST_DB");
        auto const* data = std::getenv("PROFESSION_TEST_DATA");
        ASSERT_NE(connection, nullptr);
        ASSERT_TRUE(std::string_view(connection).ends_with(";profession_services_test"));
        ASSERT_NE(data, nullptr);
        WorldDatabase.SetConnectionInfo(connection, 0, 1);
        ASSERT_EQ(WorldDatabase.Open(), 0u);
        LoadDBCStores(data);
        sSpellMgr->LoadSpellInfoStore();
        sSpellMgr->LoadSpellRanks();
        sSpellMgr->LoadSkillLineAbilityMap();
        sSpellMgr->LoadSpellRequired();
        sSpellMgr->LoadSpellLearnSkills();
        sObjectMgr->LoadItemTemplates();
        sObjectMgr->InitializeSpellInfoPrecomputedData();
        // Load real trainer NPC descriptors through the public row loader. Full creature/model
        // initialization belongs to world startup and is outside this in-process catalog fixture.
        auto creatures = WorldDatabase.Query(
            "SELECT ct.entry,difficulty_entry_1,difficulty_entry_2,difficulty_entry_3,KillCredit1,KillCredit2,"
            "name,subname,IconName,gossip_menu_id,minlevel,maxlevel,exp,faction,npcflag,speed_walk,speed_run,"
            "speed_swim,speed_flight,detection_range,`rank`,dmgschool,DamageModifier,BaseAttackTime,RangeAttackTime,"
            "BaseVariance,RangeVariance,unit_class,unit_flags,unit_flags2,dynamicflags,family,type,type_flags,lootid,"
            "pickpocketloot,skinloot,PetSpellDataId,VehicleId,mingold,maxgold,AIName,MovementType,ctm.Ground,"
            "ctm.Swim,ctm.Flight,ctm.Rooted,ctm.Chase,ctm.Random,ctm.InteractionPauseTimer,HoverHeight,HealthModifier,"
            "ManaModifier,ArmorModifier,ExperienceModifier,RacialLeader,movementId,RegenHealth,CreatureImmunitiesId,"
            "flags_extra,ScriptName FROM creature_template ct JOIN creature_default_trainer t ON t.CreatureId=ct.entry "
            "LEFT JOIN creature_template_movement ctm ON ct.entry=ctm.CreatureId");
        ASSERT_TRUE(creatures);
        do
        {
            sObjectMgr->LoadCreatureTemplate(creatures->Fetch());
        } while (creatures->NextRow());
        sObjectMgr->LoadTrainers();
        sObjectMgr->LoadCreatureDefaultTrainers();
        std::string error;
        ASSERT_TRUE(LoadCatalog(Catalog, Revision, error)) << error;
    }
    static void TearDownTestSuite()
    {
        WorldDatabase.Close();
        World.reset();
    }
    Character Human()
    {
        Character c;
        c.Guid = 12;
        c.Account = 9;
        c.Birth = 100;
        c.Level = 80;
        c.RaceMask = 1;
        c.ClassMask = 1;
        c.Faction = 0;
        c.FreePrimarySlots = 2;
        c.Human = Eligibility::Human;
        return c;
    }
    Request Engineering(std::string mode)
    {
        Request r;
        r.Operation = "boost";
        r.Skill = 202;
        r.Recipes = mode;
        r.Specialization = "gnomish";
        return r;
    }
};
TEST_F(ProfessionCatalogIntegration, AllFourteenProfessionsHaveNativeGrandMasterRanksAndLevels)
{
    ASSERT_EQ(Catalog.size(), 14u);
    RecordProperty("catalogRevision", Revision);
    for (auto const& [skill, profession] : Catalog)
    {
        ASSERT_EQ(profession.Ranks.size(), 6u) << skill;
        auto const* rank = sSpellMgr->GetSpellLearnSkill(profession.Ranks.back());
        ASSERT_NE(rank, nullptr);
        EXPECT_EQ(rank->skill, skill);
        EXPECT_EQ(rank->maxvalue, 450);
        EXPECT_EQ(rank->step, 6);
        EXPECT_LE(profession.RequiredLevel, 80);
        EXPECT_EQ(profession.Primary, skill != 129 && skill != 185 && skill != 356);
        RecordProperty("skill" + std::to_string(skill) + "RecipeEntries", int(profession.Recipes.size()));
        RecordProperty("skill" + std::to_string(skill) + "MinimumLevel", int(profession.RequiredLevel));
    }
    EXPECT_EQ(Catalog.at(202).RequiredLevel, 65);
    EXPECT_EQ(Catalog.at(182).RequiredLevel, 55);
    EXPECT_EQ(Catalog.at(185).RequiredLevel, 0);
}
TEST_F(ProfessionCatalogIntegration, RealTrainerAndJeevesDropRecipeRemainDistinct)
{
    auto trainer = BuildPlan(Engineering("trainer"), Human(), Catalog.at(202));
    ASSERT_TRUE(trainer.Error.empty());
    auto all = BuildPlan(Engineering("all"), Human(), Catalog.at(202));
    ASSERT_TRUE(all.Error.empty());
    EXPECT_NE(std::find(trainer.Recipes.begin(), trainer.Recipes.end(), 3922), trainer.Recipes.end());
    EXPECT_EQ(std::find(trainer.Recipes.begin(), trainer.Recipes.end(), 68067), trainer.Recipes.end());
    EXPECT_NE(std::find(all.Recipes.begin(), all.Recipes.end(), 68067), all.Recipes.end());
    EXPECT_GT(all.Recipes.size(), trainer.Recipes.size());
}
TEST_F(ProfessionCatalogIntegration, NativeSpecializationRecipesRespectGnomishSelection)
{
    auto plan = BuildPlan(Engineering("all"), Human(), Catalog.at(202));
    ASSERT_TRUE(plan.Error.empty());
    EXPECT_NE(std::find(plan.Recipes.begin(), plan.Recipes.end(), 12906), plan.Recipes.end());
    EXPECT_EQ(std::find(plan.Recipes.begin(), plan.Recipes.end(), 12755), plan.Recipes.end());
}
TEST_F(ProfessionCatalogIntegration, CatalogFingerprintIsStableAcrossNativeReload)
{
    std::map<uint16_t, Profession> second;
    std::string revision, error;
    ASSERT_TRUE(LoadCatalog(second, revision, error)) << error;
    EXPECT_EQ(revision, Revision);
    for (auto const& [skill, profession] : Catalog)
        EXPECT_EQ(second.at(skill).Recipes.size(), profession.Recipes.size());
}
} // namespace

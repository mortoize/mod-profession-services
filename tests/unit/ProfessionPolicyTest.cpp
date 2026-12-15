#include "ProfessionPolicy.h"
#include <gtest/gtest.h>

namespace
{
using namespace ProfessionServices;
Character Human()
{
    Character value;
    value.Guid = 12;
    value.Account = 7;
    value.Birth = 100;
    value.Level = 80;
    value.RaceMask = 1;
    value.ClassMask = 1;
    value.Faction = 0;
    value.FreePrimarySlots = 1;
    value.Human = Eligibility::Human;
    return value;
}
Profession Engineering()
{
    Profession value;
    value.Skill = 202;
    value.Key = "engineering";
    value.RequiredLevel = 65;
    value.Ranks = {4036, 4037, 4038, 12656, 30350, 51306};
    value.Recipes = {{1001, 202, {{TrainerSource, 1, 1, 0, 0, -1, {}}}, false},
                     {1002, 202, {{ItemSource, 450, 0, 0, 0, -1, {}}}, false},
                     {1003, 202, {{DiscoverySource, 450, 0, 0, 0, -1, {}}}, false}};
    return value;
}
Request Boost(std::string recipes = "all")
{
    Request value;
    value.Operation = "boost";
    value.Character = "Testchar";
    value.Skill = 202;
    value.Recipes = recipes;
    value.RequestId = "req-1";
    return value;
}
TEST(ProfessionPlanner, NewPrimaryWithFreeSlotReachesExactly450WithAllSources)
{
    auto plan = BuildPlan(Boost(), Human(), Engineering());
    ASSERT_TRUE(plan.Error.empty()) << plan.Error;
    EXPECT_EQ(plan.After.Value, 450);
    EXPECT_EQ(plan.After.Maximum, 450);
    EXPECT_EQ(plan.After.Step, 6);
    EXPECT_TRUE(plan.ConsumesSlot);
    EXPECT_EQ(plan.Ranks, Engineering().Ranks);
    EXPECT_EQ(plan.Recipes, (std::vector<uint32_t>{1001, 1002, 1003}));
}
TEST(ProfessionPlanner, ExistingPrimaryNeedsNoFreeSlotAndPreservesKnownRecipes)
{
    auto c = Human();
    c.FreePrimarySlots = 0;
    c.Skills[202] = {1, 75, 1};
    c.Spells = {4036, 1002};
    auto p = BuildPlan(Boost("trainer"), c, Engineering());
    ASSERT_TRUE(p.Error.empty());
    EXPECT_FALSE(p.ConsumesSlot);
    EXPECT_EQ(p.Recipes, (std::vector<uint32_t>{1001}));
    EXPECT_TRUE(c.Spells.contains(1002));
}
TEST(ProfessionPlanner, NewPrimaryWithoutSlotIsRejectedBeforeAnyPlan)
{
    auto c = Human();
    c.FreePrimarySlots = 0;
    auto p = BuildPlan(Boost(), c, Engineering());
    EXPECT_EQ(p.Error, "NO_PROFESSION_SLOT");
    EXPECT_TRUE(p.Recipes.empty());
    EXPECT_TRUE(p.Ranks.empty());
}
TEST(ProfessionPlanner, SecondaryDoesNotConsumePrimarySlot)
{
    auto c = Human();
    c.FreePrimarySlots = 0;
    auto profession = Engineering();
    profession.Primary = false;
    auto p = BuildPlan(Boost(), c, profession);
    ASSERT_TRUE(p.Error.empty());
    EXPECT_FALSE(p.ConsumesSlot);
}
TEST(ProfessionPlanner, NativeLevelBoundaryIsChecked)
{
    auto c = Human();
    c.Level = 64;
    EXPECT_EQ(BuildPlan(Boost(), c, Engineering()).Error, "LEVEL_TOO_LOW");
    c.Level = 65;
    EXPECT_TRUE(BuildPlan(Boost(), c, Engineering()).Error.empty());
}
TEST(ProfessionPlanner, RecipeOnlyRequiresExistingPure450AndNeverRepairsOrRaisesSkill)
{
    auto r = Boost();
    r.Operation = "recipes-all";
    auto c = Human();
    EXPECT_EQ(BuildPlan(r, c, Engineering()).Error, "PROFESSION_NOT_LEARNED");
    c.Skills[202] = {449, 450, 6};
    EXPECT_EQ(BuildPlan(r, c, Engineering()).Error, "REQUIRES_450");
    c.Skills[202] = {450, 450, 6};
    auto p = BuildPlan(r, c, Engineering());
    ASSERT_TRUE(p.Error.empty());
    EXPECT_TRUE(p.Ranks.empty());
    EXPECT_EQ(p.After.Value, 450);
    EXPECT_FALSE(p.ConsumesSlot);
    c.Skills[202] = {451, 450, 6};
    EXPECT_EQ(BuildPlan(r, c, Engineering()).Error, "REQUIRES_450");
}
TEST(ProfessionPlanner, GnomishSelectionAddsOnlyCompatibleBranch)
{
    auto c = Human();
    auto r = Boost();
    r.Specialization = "gnomish";
    auto prof = Engineering();
    prof.Recipes.push_back({1004, 202, {{TrainerSource, 200, 0, 0, 0, -1, {20219}}}, false});
    prof.Recipes.push_back({1005, 202, {{TrainerSource, 200, 0, 0, 0, -1, {20222}}}, false});
    auto p = BuildPlan(r, c, prof);
    ASSERT_TRUE(p.Error.empty());
    EXPECT_EQ(p.Specializations, (std::vector<uint32_t>{20219}));
    EXPECT_EQ(p.Recipes, (std::vector<uint32_t>{1001, 1002, 1003, 1004}));
    ASSERT_EQ(p.Excluded.size(), 1u);
    EXPECT_EQ(p.Excluded[0].Spell, 1005);
    EXPECT_EQ(p.Excluded[0].Reason, "SPECIALIZATION_REQUIRED");
}
TEST(ProfessionPlanner, ExistingConflictingSpecializationIsNeverUnlearned)
{
    auto c = Human();
    c.Spells.insert(20222);
    auto r = Boost();
    r.Specialization = "gnomish";
    auto p = BuildPlan(r, c, Engineering());
    EXPECT_EQ(p.Error, "SPECIALIZATION_CONFLICT");
    EXPECT_TRUE(p.Specializations.empty());
}
TEST(ProfessionPlanner, MissingSelectionPreservesExistingSpecialization)
{
    auto c = Human();
    c.Spells.insert(20222);
    auto p = BuildPlan(Boost(), c, Engineering());
    ASSERT_TRUE(p.Error.empty());
    EXPECT_TRUE(p.Specializations.empty());
    EXPECT_TRUE(c.Spells.contains(20222));
}
TEST(ProfessionPlanner, SmithingSubspecializationIncludesWeaponsmithParent)
{
    auto prof = Engineering();
    prof.Skill = 164;
    prof.Key = "blacksmithing";
    prof.Recipes.clear();
    auto r = Boost();
    r.Skill = 164;
    r.Specialization = "hammersmith";
    auto p = BuildPlan(r, Human(), prof);
    ASSERT_TRUE(p.Error.empty());
    EXPECT_EQ(p.Specializations, (std::vector<uint32_t>{9787, 17040}));
}
TEST(ProfessionPlanner, UnknownOrWrongProfessionSpecializationIsRejected)
{
    auto r = Boost();
    r.Specialization = "hammersmith";
    EXPECT_EQ(BuildPlan(r, Human(), Engineering()).Error, "INVALID_SPECIALIZATION");
}
TEST(ProfessionPlanner, TrainerModePreservesPreviouslyKnownOtherSources)
{
    auto c = Human();
    c.Skills[202] = {450, 450, 6};
    c.Spells.insert(1002);
    auto p = BuildPlan(Boost("trainer"), c, Engineering());
    ASSERT_TRUE(p.Error.empty());
    EXPECT_EQ(p.Recipes, (std::vector<uint32_t>{1001}));
    EXPECT_TRUE(c.Spells.contains(1002));
}
TEST(ProfessionPlanner, RecipeDependenciesAreLearnedBeforeDependants)
{
    auto prof = Engineering();
    prof.Recipes = {{30, 202, {{TrainerSource, 1, 0, 0, 0, -1, {20}}}, false},
                    {20, 202, {{TrainerSource, 1, 0, 0, 0, -1, {}}}, false}};
    auto p = BuildPlan(Boost(), Human(), prof);
    ASSERT_TRUE(p.Error.empty());
    EXPECT_EQ(p.Recipes, (std::vector<uint32_t>{20, 30}));
}
TEST(ProfessionPlanner, AlternateAcquisitionPathCanSatisfyRecipe)
{
    auto prof = Engineering();
    prof.Recipes = {{10, 202, {{TrainerSource, 1, 81, 0, 0, -1, {}}, {ItemSource, 1, 0, 0, 0, -1, {}}}, false}};
    auto p = BuildPlan(Boost(), Human(), prof);
    EXPECT_EQ(p.Recipes, (std::vector<uint32_t>{10}));
    p = BuildPlan(Boost("trainer"), Human(), prof);
    EXPECT_TRUE(p.Recipes.empty());
}
TEST(ProfessionPlanner, RaceClassFactionAndLevelExclusionsRemainExplicit)
{
    auto prof = Engineering();
    prof.Recipes = {{10, 202, {{TrainerSource, 1, 0, 2, 0, -1, {}}}, false},
                    {11, 202, {{TrainerSource, 1, 0, 0, 2, -1, {}}}, false},
                    {12, 202, {{TrainerSource, 1, 0, 0, 0, 1, {}}}, false},
                    {13, 202, {{TrainerSource, 1, 81, 0, 0, -1, {}}}, false}};
    auto p = BuildPlan(Boost(), Human(), prof);
    EXPECT_TRUE(p.Recipes.empty());
    ASSERT_EQ(p.Excluded.size(), 4u);
    EXPECT_EQ(p.Excluded[0].Reason, "RACE_RESTRICTED");
    EXPECT_EQ(p.Excluded[1].Reason, "CLASS_RESTRICTED");
    EXPECT_EQ(p.Excluded[2].Reason, "FACTION_RESTRICTED");
    EXPECT_EQ(p.Excluded[3].Reason, "LEVEL_TOO_LOW");
}
TEST(ProfessionPlanner, BotAndUnknownTargetsCannotPassAsHuman)
{
    auto c = Human();
    c.Human = Eligibility::Bot;
    EXPECT_EQ(BuildPlan(Boost(), c, Engineering()).Error, "BOT_TARGET");
    c.Human = Eligibility::Unknown;
    EXPECT_EQ(BuildPlan(Boost(), c, Engineering()).Error, "IDENTITY_UNAVAILABLE");
    c.Human = Eligibility::OfflineCandidate;
    EXPECT_TRUE(BuildPlan(Boost(), c, Engineering()).Error.empty());
}
TEST(ProfessionPlanner, AlreadyCompleteIsNoChanges)
{
    auto c = Human();
    c.Skills[202] = {450, 450, 6};
    c.Spells = {1001, 1002, 1003, 4036, 4037, 4038, 12656, 30350, 51306};
    auto p = BuildPlan(Boost(), c, Engineering());
    ASSERT_TRUE(p.Error.empty());
    EXPECT_FALSE(p.Changed());
}
TEST(ProfessionPlanner, AccountMismatchAndOversizedSkillNeverMutate)
{
    auto c = Human();
    auto r = Boost();
    r.ExpectedAccount = 8;
    EXPECT_EQ(BuildPlan(r, c, Engineering()).Error, "OWNER_CHANGED");
    r.ExpectedAccount = 0;
    c.Skills[202] = {451, 451, 6};
    EXPECT_EQ(BuildPlan(r, c, Engineering()).Error, "INVALID_PROFESSION_STATE");
}
TEST(ProfessionParser, BoostRequiresExplicitModeAndRejectsRankParameter)
{
    Request r;
    std::string error;
    EXPECT_FALSE(Parse("boost Testchar --profession engineering --request-id a", r, error));
    EXPECT_EQ(error, "RECIPE_MODE_REQUIRED");
    EXPECT_FALSE(Parse("boost Testchar --profession engineering --recipes all --rank 375 --request-id a", r, error));
    EXPECT_EQ(error, "UNKNOWN_OPTION");
    ASSERT_TRUE(Parse("boost Testchar --profession engineering --recipes trainer --specialization gnomish --request-id "
                      "a --format json",
                      r, error));
    EXPECT_EQ(r.Skill, 202);
    EXPECT_EQ(r.Recipes, "trainer");
    EXPECT_EQ(r.Specialization, "gnomish");
}
TEST(ProfessionParser, DuplicateUnknownControlAndMissingRequestAreRejected)
{
    Request r;
    std::string e;
    EXPECT_FALSE(Parse("boost T --profession engineering --recipes all --recipes trainer --request-id a", r, e));
    EXPECT_EQ(e, "DUPLICATE_OPTION");
    EXPECT_FALSE(Parse("recipes-all T --profession engineering", r, e));
    EXPECT_EQ(e, "REQUEST_ID_REQUIRED");
    EXPECT_FALSE(Parse("recipes-all T\n --profession engineering --request-id a", r, e));
    EXPECT_EQ(e, "INVALID_CHARACTER");
    EXPECT_FALSE(Parse("recipes-all T --profession riding --request-id a", r, e));
    EXPECT_EQ(e, "INVALID_PROFESSION");
}
TEST(ProfessionParser, RecipeOnlyHasFixedAllModeAndNumericSkillIsWhitelisted)
{
    Request r;
    std::string e;
    ASSERT_TRUE(Parse("recipes-all Testchar --profession 202 --request-id a", r, e));
    EXPECT_EQ(r.Skill, 202);
    EXPECT_EQ(r.Recipes, "all");
    EXPECT_FALSE(Parse("recipes-all T --profession engineering --recipes trainer --request-id a", r, e));
    EXPECT_EQ(e, "INVALID_RECIPE_MODE");
    EXPECT_FALSE(Parse("recipes-all T --profession 65535 --request-id a", r, e));
    EXPECT_EQ(e, "INVALID_PROFESSION");
}
TEST(ProfessionJobs, CancellationAndRestartRespectCommitBoundary)
{
    EXPECT_TRUE(Transition("queued", "cancelled"));
    EXPECT_FALSE(Transition("applying", "cancelled"));
    EXPECT_FALSE(Transition("completed", "queued"));
    EXPECT_FALSE(Transition("applying", "queued"));
    EXPECT_TRUE(Transition("applying", "queued", true));
    EXPECT_TRUE(Transition("applying", "completed"));
}
TEST(ProfessionJobs, CommitAcknowledgementAndUncertainOutcomeCannotBecomeFalseFailure)
{
    EXPECT_EQ(ResolveCommit(true, false, false), "completed");
    EXPECT_EQ(ResolveCommit(false, true, false), "completed");
    EXPECT_EQ(ResolveCommit(false, false, false), "reconciling");
    EXPECT_EQ(ResolveCommit(false, false, true), "failed");
    EXPECT_TRUE(SameRequest("account:1", "a", "account:1", "a"));
    EXPECT_FALSE(SameRequest("account:1", "a", "account:2", "a"));
    EXPECT_FALSE(SameRequest("account:1", "a", "account:1", "b"));
}
TEST(ProfessionJson, EscapesControlAndQuotesWithoutChangingUtf8)
{
    EXPECT_EQ(JsonString("a\n\"\\"), "\"a\\n\\\"\\\\\"");
    EXPECT_EQ(JsonString("\x01"), "\"\\u0001\"");
    EXPECT_EQ(JsonString("árvíz"), "\"árvíz\"");
}
TEST(ProfessionPlanner, CrossProfessionRequirementUsesOtherPureSkill)
{
    auto prof = Engineering();
    Acquisition path;
    path.Sources = ItemSource;
    path.RequiredSkill = 300;
    path.RequiredSkillLine = 164;
    prof.Recipes = {{10, 202, {path}, false}};
    auto c = Human();
    auto p = BuildPlan(Boost(), c, prof);
    ASSERT_EQ(p.Excluded.size(), 1u);
    EXPECT_EQ(p.Excluded[0].Reason, "SKILL_TOO_LOW");
    EXPECT_TRUE(p.Recipes.empty());
    c.Skills[164] = {299, 450, 6};
    EXPECT_TRUE(BuildPlan(Boost(), c, prof).Recipes.empty());
    c.Skills[164].Value = 300;
    EXPECT_EQ(BuildPlan(Boost(), c, prof).Recipes, (std::vector<uint32_t>{10}));
}
TEST(ProfessionPlanner, ContradictoryOrOrphanSpecializationsAreRejectedWithoutSelection)
{
    auto c = Human();
    c.Spells = {20219, 20222};
    EXPECT_EQ(BuildPlan(Boost(), c, Engineering()).Error, "INVALID_SPECIALIZATION_STATE");
    auto prof = Engineering();
    prof.Skill = 164;
    prof.Recipes.clear();
    auto r = Boost();
    r.Skill = 164;
    c.Spells = {17039};
    EXPECT_EQ(BuildPlan(r, c, prof).Error, "INVALID_SPECIALIZATION_STATE");
}
TEST(ProfessionPlanner, UnavailableSourcesAndDependencyCyclesAreExcluded)
{
    auto prof = Engineering();
    prof.Recipes = {{10, 202, {{0, 1, 0, 0, 0, -1, {}}}, false},
                    {20, 202, {{ItemSource, 1, 0, 0, 0, -1, {30}}}, false},
                    {30, 202, {{ItemSource, 1, 0, 0, 0, -1, {20}}}, false}};
    auto p = BuildPlan(Boost(), Human(), prof);
    EXPECT_TRUE(p.Recipes.empty());
    ASSERT_EQ(p.Excluded.size(), 3u);
    EXPECT_EQ(p.Excluded[0].Reason, "SOURCE_UNPROVEN");
    EXPECT_EQ(p.Excluded[1].Reason, "PREREQUISITE_REQUIRED");
}
TEST(ProfessionPlanner, UtilityAbilitiesAreReportedSeparatelyFromCraftingRecipes)
{
    auto prof = Engineering();
    prof.Recipes = {{31252, 202, {{TrainerSource, 1, 0, 0, 0, -1, {}}}, true}};
    auto p = BuildPlan(Boost(), Human(), prof);
    EXPECT_TRUE(p.Recipes.empty());
    EXPECT_EQ(p.Utilities, (std::vector<uint32_t>{31252}));
}
TEST(ProfessionPlanner, FrozenPlanChangesWithIncarnationOwnerCatalogOrKnownSpells)
{
    auto c = Human();
    auto r = Boost();
    auto p = BuildPlan(r, c, Engineering());
    auto original = p.Canonical(r, c, "a");
    EXPECT_NE(original, p.Canonical(r, c, "b"));
    ++c.Birth;
    EXPECT_NE(original, p.Canonical(r, c, "a"));
    c = Human();
    ++c.Account;
    EXPECT_NE(original, p.Canonical(r, c, "a"));
    c = Human();
    c.Spells.insert(1002);
    EXPECT_NE(original, p.Canonical(r, c, "a"));
}
TEST(ProfessionAchievements, NormalAchievementsRemainEnabledDuringProfessionGrant)
{
    EXPECT_TRUE(AllowAchievement(false, true, false, false));
}
TEST(ProfessionAchievements, RealmFirstIsDeniedDuringGrantAndByPersistedExclusion)
{
    EXPECT_FALSE(AllowAchievement(true, true, false, false));
    EXPECT_FALSE(AllowAchievement(true, false, true, false));
    EXPECT_TRUE(AllowAchievement(true, false, false, false));
}
TEST(ProfessionAchievements, MailRewardCannotEscapeTheAtomicMutation)
{
    EXPECT_FALSE(AllowAchievement(false, true, false, true));
    EXPECT_TRUE(AllowAchievement(false, false, false, true));
}
TEST(ProfessionPlanner, AlchemySpecializationKeepsNativeLevelBoundary)
{
    auto profession = Engineering();
    profession.Skill = 171;
    profession.Key = "alchemy";
    profession.Recipes.clear();
    profession.Ranks = {2259, 3101, 3464, 11611, 28596, 51304};
    auto request = Boost();
    request.Skill = 171;
    request.Specialization = "potion";
    auto c = Human();
    c.Level = 67;
    EXPECT_EQ(BuildPlan(request, c, profession).Error, "SPECIALIZATION_LEVEL_TOO_LOW");
    c.Level = 68;
    auto plan = BuildPlan(request, c, profession);
    ASSERT_TRUE(plan.Error.empty());
    EXPECT_EQ(plan.Specializations, (std::vector<uint32_t>{28675}));
}
} // namespace

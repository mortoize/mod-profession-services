#include "ProfessionExecution.h"
#include <gtest/gtest.h>
#include <vector>

namespace
{
using namespace ProfessionServices;
struct Port final : ExecutionPort
{
    int Skill = 120;
    std::vector<int> Recipes{1};
    int SavedSkill = 120;
    std::vector<int> SavedRecipes{1};
    bool CaptureAllowed = true;
    bool Veto = false;
    bool Postcondition = true;
    bool RestoreAllowed = true;
    bool Quarantined = false;
    int Commits = 0;
    CommitResult CommitOutcome = CommitResult::Committed;
    bool Capture() override { return CaptureAllowed; }
    std::string Apply() override
    {
        Skill = 450;
        Recipes.push_back(2);
        return Veto ? "SPELL_LEARN_VETO" : "";
    }
    bool Verify() override { return Postcondition; }
    CommitResult Commit() override
    {
        ++Commits;
        if (CommitOutcome == CommitResult::Committed)
        {
            SavedSkill = Skill;
            SavedRecipes = Recipes;
        }
        return CommitOutcome;
    }
    bool Restore() override
    {
        if (!RestoreAllowed)
            return false;
        Skill = 120;
        Recipes = {1};
        return true;
    }
    void Quarantine() override { Quarantined = true; }
};
TEST(ProfessionExecution, SuccessfulCommitPersistsSkillAndRecipesTogether)
{
    Port port;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "completed");
    EXPECT_EQ(port.SavedSkill, 450);
    EXPECT_EQ(port.SavedRecipes, (std::vector<int>{1, 2}));
    EXPECT_EQ(port.Commits, 1);
    EXPECT_FALSE(port.Quarantined);
}
TEST(ProfessionExecution, SnapshotFailureMakesNoChangeAndDoesNotCommit)
{
    Port port;
    port.CaptureAllowed = false;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "rejected");
    EXPECT_EQ(port.Skill, 120);
    EXPECT_EQ(port.Recipes, (std::vector<int>{1}));
    EXPECT_EQ(port.Commits, 0);
}
TEST(ProfessionExecution, LearnVetoRestoresOriginalSkillAndRecipesWithoutCommit)
{
    Port port;
    port.Veto = true;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "failed");
    EXPECT_EQ(result.Error, "SPELL_LEARN_VETO");
    EXPECT_EQ(port.Skill, 120);
    EXPECT_EQ(port.Recipes, (std::vector<int>{1}));
    EXPECT_EQ(port.Commits, 0);
}
TEST(ProfessionExecution, PostconditionFailureCannotBeMarkedCompleted)
{
    Port port;
    port.Postcondition = false;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "failed");
    EXPECT_EQ(port.Skill, 120);
    EXPECT_EQ(port.Commits, 0);
}
TEST(ProfessionExecution, RejectedCommitRestoresMemoryAndRetainsPersistedOriginal)
{
    Port port;
    port.CommitOutcome = CommitResult::Rejected;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "failed");
    EXPECT_EQ(port.Skill, 120);
    EXPECT_EQ(port.SavedSkill, 120);
    EXPECT_EQ(port.Recipes, (std::vector<int>{1}));
    EXPECT_EQ(port.SavedRecipes, (std::vector<int>{1}));
}
TEST(ProfessionExecution, UncertainCommitIsQuarantinedAndNeverReportedUnused)
{
    Port port;
    port.CommitOutcome = CommitResult::Unknown;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "reconciling");
    EXPECT_TRUE(port.Quarantined);
    EXPECT_NE(result.State, "failed");
    EXPECT_NE(result.State, "completed");
}
TEST(ProfessionExecution, UnprovenRollbackIsQuarantined)
{
    Port port;
    port.Veto = true;
    port.RestoreAllowed = false;
    auto result = Execute(port);
    EXPECT_EQ(result.State, "reconciling");
    EXPECT_EQ(result.Error, "ROLLBACK_UNPROVEN");
    EXPECT_TRUE(port.Quarantined);
    EXPECT_EQ(port.Commits, 0);
}
} // namespace

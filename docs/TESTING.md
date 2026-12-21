# Testing and acceptance record

[Documentation](README.md) · [Contributing](../CONTRIBUTING.md) · [Operations](OPERATIONS.md)

Evidence date: **2026-12-15**. Development version: **0.1.0-RC1**.

## Environment and method

The checks used a Windows worktree, an isolated Debian/WSL source snapshot and Docker builds. The exact own core and Playerbots commits are recorded in [compatibility.json](../compatibility.json); their source checkouts were unchanged. Every module C++ translation unit and test was compiled with Clang 21.1.8 in C++20 mode. Native checks also used `-Wall -Wextra -Werror`, without PCH.

A separate copy of the pinned fork's previous build supplied unchanged core/module objects as a cache. All new module units, the generated module loader and the new tests were recompiled; `worldserver` and native `unit_tests` were relinked. This was not a complete cache-free core rebuild. The isolated snapshot has no usable Git metadata, so its binary revision string is `Archived/unknown`; explicit source commit pins establish the source identity.

Toolchain image: `sha256:8b3c5d69fc574753ed440f8888f8bbcfd8329b15414dfbfcb977472af09f729b`. ICU development and Clang runtime packages were added inside the disposable verification container. The Clang runtime search path was aligned with the same 21.1.8 package. Product Dockerfiles and deployment sources were unchanged.

MySQL 8.4.13 ran separately, without a published network port. Its database name was `profession_services_test`, which the fixtures explicitly require. Database tests use the module's actual prepared-statement pool. Character tables came from the core schema without personal character records.

Catalog tests load read-only local 3.3.5a DBCs and the pinned core's base world SQL data. DBC override tables missing from the base SQL are empty fixture tables, with no fabricated override records. Native spell, skill, item and trainer loaders run. Real trainer NPC descriptors use the public native row loader; full world/map/client startup does not run. The fixture mocks the required world configuration.

## Results

- **40 portable GoogleTest cases passed with ASan and UBSan**, with successful CTest discovery and XML/JUnit exports.
- **51 native cases passed:** those same 40 cases, plus 7 real MySQL integration tests and 4 real-data catalog tests. The final process exit code was 0, with no failed or skipped cases.
- Reports were checked by testcase identity/count and child failure/error/skipped elements. A GoogleTest suite-initialization failure does not necessarily appear in the root failure counter alone.
- The C++ formatter, core C++ codestyle checker and Git whitespace checks passed.

The initial red policy run failed all 24 initial cases against stubs; the implemented policy then passed all 24. Additional fault cases and native checks expanded the suite. Native fixture gaps and an incorrect quest column name were corrected before the final run. Copper Bolts is the explicit trainer-recipe example: Rough Blasting Powder is learned automatically and is not an explicit trainer-plan addition.

| Requirement | Evidence |
|---|---|
| A new primary profession reaches exactly 450/450 | `ProfessionPlanner.NewPrimaryWithFreeSlotReachesExactly450WithAllSources` |
| Existing profession needs no free slot; a new primary requires one | `ProfessionPlanner.ExistingPrimaryNeedsNoFreeSlotAndPreservesKnownRecipes`, `ProfessionPlanner.NewPrimaryWithoutSlotIsRejectedBeforeAnyPlan` |
| Secondary professions consume no primary slot | `ProfessionPlanner.SecondaryDoesNotConsumePrimarySlot`, `ProfessionCatalogIntegration.AllFourteenProfessionsHaveNativeGrandMasterRanksAndLevels` |
| Native level and specialization boundaries | `ProfessionPlanner.NativeLevelBoundaryIsChecked`, `ProfessionPlanner.AlchemySpecializationKeepsNativeLevelBoundary` |
| Recipe-only requires an existing pure 450 profession | `ProfessionPlanner.RecipeOnlyRequiresExistingPure450AndNeverRepairsOrRaisesSkill` |
| Trainer/all distinction using real trainer and Jeeves drop recipes | `ProfessionCatalogIntegration.RealTrainerAndJeevesDropRecipeRemainDistinct` |
| Gnomish selection, preservation and conflict rejection | `ProfessionCatalogIntegration.NativeSpecializationRecipesRespectGnomishSelection`, `ProfessionPlanner.MissingSelectionPreservesExistingSpecialization`, `ProfessionPlanner.ExistingConflictingSpecializationIsNeverUnlearned` |
| Smithing subspecialization includes its parent | `ProfessionPlanner.SmithingSubspecializationIncludesWeaponsmithParent` |
| Recipe restrictions, other-profession requirements and prerequisite order | `ProfessionPlanner.RaceClassFactionAndLevelExclusionsRemainExplicit`, `ProfessionPlanner.CrossProfessionRequirementUsesOtherPureSkill`, `ProfessionPlanner.RecipeDependenciesAreLearnedBeforeDependants` |
| Bot and unknown identity rejection in policy | `ProfessionPlanner.BotAndUnknownTargetsCannotPassAsHuman` |
| Ordinary achievements, realm-first exclusion and mail-reward boundary | `ProfessionAchievements.NormalAchievementsRemainEnabledDuringProfessionGrant`, `ProfessionAchievements.RealmFirstIsDeniedDuringGrantAndByPersistedExclusion`, `ProfessionAchievements.MailRewardCannotEscapeTheAtomicMutation` |
| Request identity and exclusive target reservation | `ProfessionStoreIntegration.RequestIdentityIsDurableActorAndRealmScoped`, `ProfessionStoreIntegration.ActiveTargetIsExclusiveUntilDurableCancellation` |
| Atomic persistence and real SQL rollback | `ProfessionStoreIntegration.AtomicSkillSpellAndReceiptSurviveReconnection`, `ProfessionStoreIntegration.StatementFailureRollsBackSkillSpellAndCompletionMarker` |
| Achievement, criteria, title and exclusion share the save transaction | `ProfessionStoreIntegration.AchievementCriteriaTitleAndRealmFirstExclusionShareCompletionTransaction` |
| Restart rules and stable catalog fingerprint | `ProfessionStoreIntegration.RecoveryIsRealmScopedAndKeepsCommittedRequestsTerminal`, `ProfessionCatalogIntegration.CatalogFingerprintIsStableAcrossNativeReload` |
| Teaching veto and uncertain commit outcome | `ProfessionExecution.LearnVetoRestoresOriginalSkillAndRecipesWithoutCommit`, `ProfessionExecution.UncertainCommitIsQuarantinedAndNeverReportedUnused`, `ProfessionExecution.UnprovenRollbackIsQuarantined` |

## Running the checks

For portable checks, install GoogleTest or pass the core's GoogleTest source directory through `PROFESSION_GTEST_SOURCE`:

```bash
cmake -S . -B /tmp/profession-tests -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DPROFESSION_SANITIZERS=ON
jobs=$(nproc)
test "$jobs" -gt 0
cmake --build /tmp/profession-tests --parallel "$jobs"
ctest --test-dir /tmp/profession-tests --output-on-failure
```

For native checks, configure a separate pinned-core test build with `-DBUILD_TESTING=ON -DPROFESSION_DB_TESTS=ON`, then run `unit_tests --gtest_filter='Profession*'`. Set `PROFESSION_TEST_DB` to a disposable database named `profession_services_test`, and `PROFESSION_TEST_DATA` to the parent of the local `dbc/` directory, with a trailing slash. The fixtures require the character/world schemas and data described above and delete character/job test records. Never run them on a live database. Direct native coverage output to a separate empty `GCOV_PREFIX` directory.

## Reviewed diagnostics

The core SQL linter's content checks also ran against the additive DDL. Two rules do not apply to this migration: it demands a DELETE before every INSERT and interprets charset names and `ON UPDATE CURRENT_TIMESTAMP` as column names. The idempotent schema-version INSERT deliberately preserves existing data. The migration was applied repeatedly on real MySQL, and prepared-statement tests exercise its schema. Terminator and whitespace issues were corrected.

The Clang static analyzer ran on all four source translation units. Three apparent allocation leaks are native script registrations: `ScriptRegistry` takes ownership and its `Unload` deletes those instances. One additional dead-store diagnostic refers to unchanged core `Hyperlinks.h`. No analyzer finding remained on the module's teaching/save paths. The final native run used a separate coverage directory instead of the cache's earlier GCDA files.

## ICC repair branch, 2026-12-20

The `fix/icc-playerbot-repairs-20261220` branch adds module-pool keepalive and bounded retries for failed
pre-mutation login reads. Its portable Clang test run passed all 42 tests (zero failures/skips), including
two login-backoff regressions, with AddressSanitizer leak detection and UndefinedBehaviorSanitizer enabled.
The isolated native Clang 21 build compiled and linked the core, Playerbots, this module, `worldserver`,
`authserver` and `unit_tests`. All changed C++ translation units also passed a separate `-Werror` check
using the native build's flags. Existing warnings in other modules remain outside this change.

All **55 native profession cases passed**, with zero failures or skips: 42 policy cases, 9 real MySQL
integration cases and 4 real-data catalog cases. The new connection tests set an actual one-second session
idle timeout: periodic keepalive preserves the connection, while an idle read reconnects and receives a new
connection ID. The disposable `profession_services_test` database used core base world data, empty character
tables and the module schema. Two missing, empty DBC override tables were added from the core's canonical
`2026_09_21_05.sql` migration after the first catalog setup attempt failed; no override records were invented.

The combined native regression run passed 7,130 cases, including all 134 required regressions; another 5,479
cases were skipped and one was disabled. These counts do not claim client or live-server acceptance.
Unknown mutation/commit outcomes are never retried by the login scheduler.

## Acceptance boundary

This evidence covers policy, native compilation/linking, SQL transactions and catalog behavior. It does not establish full player-client **SOAP -> normal login -> skill/spell/achievement -> relog** server acceptance. Active SelfBot recognition and native Player compensation fault injection also need full runtime acceptance. Execution-coordinator fault tests use an independent port; they do not replace testing the native Player adapter.

Before stable or live activation, verify with a normal human client: new/existing primary professions, secondary professions, trainer/all modes, the 449/450 recipe-only boundary, gnomish/goblin branches, ordinary achievements, realm-first exclusion, SelfBot, relog and process restart. Use a separate server environment and separately authorized deployment. This is an RC candidate. Private execution reports, databases and DBC files are excluded from the source package.


## Native admission candidate, 2026-12-20

The new branch participates in generic character/account admission through queued execution and actual module-pool
completion. 42 portable ASan/UBSan cases and all 55 native policy/database/catalog cases passed again in an isolated
profession_services_test fixture. The paired native server linked, the changed writer passed no-PCH Werror, and
official AC codestyle passed. The full combined suite passed 7189 cases and all 158 mandatory regressions; 5479 skips
and 1 disabled are reported separately. Existing idempotent request lookup precedes a new admission refusal.
This candidate requires the paired admission core; previous release compatibility remains historical.

## Independent maintenance, 2026-12-21

The only module C++ change is the source version constant, from 0.1.2-RC1 to 0.1.3-RC1.
All 42 portable cases passed again with AddressSanitizer leak detection and UndefinedBehaviorSanitizer enabled;
the complete module C++ codestyle check also passed. The matching WotLK Deployment RC records the final
integrated source lock, native compile/link, required regression results and image identities. Earlier real-MySQL
and real-data evidence above remains dated historical evidence; it is not counted as a new fixture execution.
No new native-client acceptance or production deployment is claimed.

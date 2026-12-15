# Ellenőrzési jegyzőkönyv

Dátum: 2026-12-15. Fejlesztési változat: 0.1.0-RC1.

## Környezet és módszer

Windows worktree, elkülönített Debian/WSL forrásmásolat és Docker build. A core és Playerbots forráscommitjai a `compatibility.json` fájlban szerepelnek. Ezek munkapéldányai változatlanok. A modul minden C++ fordítási egysége és tesztje Clang 21.1.8-cal, C++20 módban fordult; a natív ellenőrzés `-Wall -Wextra -Werror` opciókat is használt, PCH nélkül.

A változatlan core-/modul-objektumokhoz a rögzített fork korábbi buildjének külön másolata szolgált cache-ként. Az új modul, a generált modulbetöltő és az új tesztek újrafordultak, majd a worldserver és a natív unit_tests újralinkelődött. Ez nem teljes, cache nélküli core-újrafordítás. A Git-metaadat nélküli izolált snapshot bináris verziósztringje `Archived/unknown`; a forrásazonosságot az explicit commitok rögzítik.

Toolchain image: `sha256:8b3c5d69fc574753ed440f8888f8bbcfd8329b15414dfbfcb977472af09f729b`. Az eldobható ellenőrző konténerben ICU fejlesztői és Clang runtime csomagokat kellett pótolni. A Clang runtime keresési útvonalát az azonos 21.1.8-as csomaghoz igazítottuk. Termék-Dockerfile és deploy-forrás nem módosult.

A MySQL 8.4.13 adatbázis külön, hálózati port nélkül futott. Neve `profession_services_test`; a fixture ezt kifejezetten megköveteli. Az adatbázistesztek a modul valódi prepared statement poolját használják. A karaktertáblák a core sémájából készültek, személyes karakteradat nélkül.

A katalógustesztek helyi, csak olvasott 3.3.5a DBC-ket és a rögzített core base world SQL-adatait töltik be. A base SQL-ből hiányzó DBC override táblák a fixture-ben üres táblák; nincs szimulált override-adat. A natív spell-, skill-, item- és trainer-loaderek futnak. A trainer NPC-leírásokat a nyilvános natív sorbetöltő tölti be; teljes világ-/map-/kliensindítás nincs. A fixture a szükséges world-konfigurációt mockolja.

## Eredmények

- 40 hordozható GoogleTest-eset ASan és UBSan mellett, sikeres CTest-felfedezéssel és XML/JUnit exporttal.
- 51 natív eset: ugyanaz a 40 eset, továbbá 7 valódi MySQL-integrációs és 4 valódi adatbetöltéses katalógusteszt. A végleges futás kilépési kódja 0; hibás és kihagyott eset nincs.
- A riportokat név, darabszám, failure/error és skipped elemek szerint is ellenőrizni kell; a GoogleTest suite-inicializálási hiba önmagában nem feltétlenül jelenik meg a gyökér failure számlálójában.
- A C++ formatter, a core C++ codestyle ellenőrző és a Git whitespace ellenőrzése futott.

A kezdeti piros policy-futásban mind a 24 kezdeti eset megbukott az üres megvalósításon; az implementált policy után mind a 24 átment. A további hibaforgatókönyvek és natív tesztek ezután bővítették a készletet. A natív fixture hiányait és a quest mezőnévhibát a végleges futás előtt javítottuk. Az automatikusan megtanult Rough Blasting Powder helyett a ténylegesen trainerből tanított Copper Bolts a trainerforrás tesztpéldája.

| Requirement | Evidence |
|---|---|
| Új elsődleges szakma pontosan 450/450 | `ProfessionPlanner.NewPrimaryWithFreeSlotReachesExactly450WithAllSources` |
| Meglévő szakma szabad hely nélkül; új szakma hely nélkül tiltott | `ProfessionPlanner.ExistingPrimaryNeedsNoFreeSlotAndPreservesKnownRecipes`, `ProfessionPlanner.NewPrimaryWithoutSlotIsRejectedBeforeAnyPlan` |
| Másodlagos szakma nem fogyaszt elsődleges helyet | `ProfessionPlanner.SecondaryDoesNotConsumePrimarySlot`, `ProfessionCatalogIntegration.AllFourteenProfessionsHaveNativeGrandMasterRanksAndLevels` |
| Natív szintkövetelmény, specializációs határ | `ProfessionPlanner.NativeLevelBoundaryIsChecked`, `ProfessionPlanner.AlchemySpecializationKeepsNativeLevelBoundary` |
| Recipe-only csak meglévő, tiszta 450-en | `ProfessionPlanner.RecipeOnlyRequiresExistingPure450AndNeverRepairsOrRaisesSkill` |
| Trainer/all különbség valódi trainer- és Jeeves drop-recepttel | `ProfessionCatalogIntegration.RealTrainerAndJeevesDropRecipeRemainDistinct` |
| Gnomish választás, meglévő specializáció megőrzése, ütközés tiltása | `ProfessionCatalogIntegration.NativeSpecializationRecipesRespectGnomishSelection`, `ProfessionPlanner.MissingSelectionPreservesExistingSpecialization`, `ProfessionPlanner.ExistingConflictingSpecializationIsNeverUnlearned` |
| Smithing szülőspecializáció | `ProfessionPlanner.SmithingSubspecializationIncludesWeaponsmithParent` |
| Receptkorlátok, másik szakma és sorrendi előfeltétel | `ProfessionPlanner.RaceClassFactionAndLevelExclusionsRemainExplicit`, `ProfessionPlanner.CrossProfessionRequirementUsesOtherPureSkill`, `ProfessionPlanner.RecipeDependenciesAreLearnedBeforeDependants` |
| Bot és bizonytalan azonosság elutasítása a policyban | `ProfessionPlanner.BotAndUnknownTargetsCannotPassAsHuman` |
| Normál achievement, realm-first kizárás, mail-jutalom korlát | `ProfessionAchievements.NormalAchievementsRemainEnabledDuringProfessionGrant`, `ProfessionAchievements.RealmFirstIsDeniedDuringGrantAndByPersistedExclusion`, `ProfessionAchievements.MailRewardCannotEscapeTheAtomicMutation` |
| Request azonosság és karakterfoglalás | `ProfessionStoreIntegration.RequestIdentityIsDurableActorAndRealmScoped`, `ProfessionStoreIntegration.ActiveTargetIsExclusiveUntilDurableCancellation` |
| Közös mentés és valódi SQL-visszagörgetés | `ProfessionStoreIntegration.AtomicSkillSpellAndReceiptSurviveReconnection`, `ProfessionStoreIntegration.StatementFailureRollsBackSkillSpellAndCompletionMarker` |
| Achievement, criteria, title és kizárás közös mentése | `ProfessionStoreIntegration.AchievementCriteriaTitleAndRealmFirstExclusionShareCompletionTransaction` |
| Újraindítási szabály és stabil katalógus | `ProfessionStoreIntegration.RecoveryIsRealmScopedAndKeepsCommittedRequestsTerminal`, `ProfessionCatalogIntegration.CatalogFingerprintIsStableAcrossNativeReload` |
| Tanítási vétó és bizonytalan commit | `ProfessionExecution.LearnVetoRestoresOriginalSkillAndRecipesWithoutCommit`, `ProfessionExecution.UncertainCommitIsQuarantinedAndNeverReportedUnused`, `ProfessionExecution.UnprovenRollbackIsQuarantined` |

## Futtatás

Hordozható teszt, telepített GoogleTesttel, vagy a core által használt GoogleTest forrását a `PROFESSION_GTEST_SOURCE` változóban megadva:

```bash
cmake -S . -B /tmp/profession-tests -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DPROFESSION_SANITIZERS=ON
jobs=$(nproc)
test "$jobs" -gt 0
cmake --build /tmp/profession-tests --parallel "$jobs"
ctest --test-dir /tmp/profession-tests --output-on-failure
```

Natív esetek: a pinelt core külön tesztbuildjében `-DBUILD_TESTING=ON -DPROFESSION_DB_TESTS=ON`, majd `unit_tests --gtest_filter='Profession*'`. Ehhez a `PROFESSION_TEST_DB` kapcsolati változó egy eldobható `profession_services_test` adatbázisra mutasson, a `PROFESSION_TEST_DATA` pedig a helyi `dbc/` könyvtár szülőjére, záró perjellel. A fixture a fenti characters és world sémát/adatokat igényli; a karakter- és jobtáblákat törli. Éles adatbázison nem futtatható. A natív coverage-kimenetet külön, üres `GCOV_PREFIX` könyvtárba kell irányítani.

## Értelmezett diagnosztikák

A core SQL-linter tartalmi ellenőrzései az additív DDL-en is futottak. Két, a modul migrációjára nem alkalmazható szabály jelzett: minden INSERT elé DELETE-et követel, illetve a charset-neveket és az `ON UPDATE CURRENT_TIMESTAMP` kulcsszót is oszlopnévként kezeli. A schema-version idempotens INSERT-je szándékosan nem töröl előtte adatot. A migrációt valódi MySQL-en ismételten alkalmaztuk, a sémát a prepared statement tesztek ellenőrzik. A terminátor- és whitespace hibák javítva vannak.

A Clang static analyzer négy forrásegységen futott. Három script-regisztrációra téves memóriaszivárgást jelez: a natív `ScriptRegistry` veszi át a példányokat és az `Unload` törli őket. Egy további dead-store jelzés a változatlan core `Hyperlinks.h` fájljára vonatkozik. A modul tanítási és mentési útvonalán nem maradt analyzer-finding. A natív cache korábbi GCDA-fájljai helyett külön coverage-könyvtár szolgál a végleges futáshoz.

## Elfogadási határ

Ezek a bizonyítékok policy-, natív fordítási/linkelési, SQL-tranzakciós és katalógusellenőrzések. Nem igazolják a teljes játékosklienses SOAP → normál login → skill/spell/achievement → relog folyamat szerveres elfogadását. Az aktív SelfBot felismerésének és a natív Player-visszaállításnak a teljes runtime útja is ilyen elfogadási ellenőrzés tárgya. A végrehajtási koordinátor hibainjektálása független porttal történik; ez nem helyettesíti a natív Player objektummal végzett elfogadást.

Stabil vagy éles aktiválás előtt ellenőrizendő normál emberi klienssel: új és meglévő elsődleges szakma, másodlagos szakma, trainer/all mód, 449/450 recipe-only határ, gnomish/goblin ág, normál achievement és realm-first kizárás, SelfBot, újrabelépés és folyamat-újraindítás. Az ellenőrzésre külön szerverkörnyezet és telepítési engedély szükséges. A fejlesztési jelölt RC; a privát futási riportok, adatbázisok és DBC-fájlok nem kerülnek a forráscsomagba.

# Own maintenance rules — precedence

Read MAINTENANCE.md and maintenance.json. This is Mortoize's independently maintained repository.
Upstream PRs are forbidden in every circumstance. No upstream writes. Own base: `main`.
The approved 2026-12-21 maintenance task authorizes isolated builds/tests, own integration and RC publication.
Deployment to a running server remains separate. Current guidance overrides inherited upstream branch/PR rules below.

# Module development

Read `D:/WotLK/DEVELOPMENT_RULES.md` when working in the author's environment. This is a standalone module; do not modify AzerothCore, Playerbots, portal, or deployment sources for its implementation.

Default branch: `main`. Work on `feature/` or `fix/` branches. Repository visibility follows its current GitHub setting. User acceptance precedes merge and versioned Release; a Release is not a deployment. Upstream PRs are forbidden without exceptions.

All published repository documentation and GitHub-facing descriptions, templates, changelogs and release notes must be English. Follow the established Mortoize addon repository standard: gold/blue light/dark artwork under `docs/branding`, clear product documentation, support/contribution/security/credits pages and the verified https://buymeacoffee.com/mortoize support link. Badges must describe actual workflow, release and validation status; never invent a passing CI or published download. Runtime acceptance limits stay explicit.

Use C++20 and the pinned native APIs in `compatibility.json`. Database mutations must use prepared statements. Never weaken a failed or uncertain transaction into a successful receipt or an unused proof. Preserve existing player skills, spells, native achievements, titles and dirty state.

Tests: portable GoogleTest/CTest in `tests/unit`; native in-process database/catalog tests in `tests/integration`, opt-in with `PROFESSION_DB_TESTS=ON`. Integration tests may run only against a disposable database named `profession_services_test`. Test results, credentials, extracted DBC files and runtime snapshots stay outside the stageable worktree. No live-stack e2e harness is part of this module.

Run the C++ formatter, AzerothCore codestyle checks, portable sanitizer suite, native compile/link and applicable integration tests before reporting a candidate. Record actual results in `docs/TESTING.md`; do not infer client acceptance from unit tests.

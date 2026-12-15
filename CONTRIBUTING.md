# Contributing

Target the own AzerothCore/Playerbots commits in [compatibility.json](compatibility.json), original WoW 3.3.5a/build 12340 and C++20. Keep implementation changes inside this standalone module. Preserve native skill/spell ownership, character identity, profession slots, specialization rules and the atomic receipt boundary.

Use a focused `feature/` or `fix/` branch. Describe the concrete problem, resulting behavior and validation. Run the applicable checks in [Testing](docs/TESTING.md). Use a disposable `profession_services_test` database for integration checks. Record actual client/server acceptance separately from offline checks.

## Documentation and presentation

All published repository documentation, GitHub-facing descriptions, templates, changelog entries and release notes must be **English**. Keep API identifiers and actual WoW names unchanged. Preserve command examples, test names and the documented acceptance limits when editing prose.

Follow the [gold/blue visual identity](docs/branding/README.md): theme-aware light/dark wordmarks, local versioned assets, clear navigation, factual status badges, support links and original component credits. Do not advertise a passing workflow or published download that does not exist. Source artwork belongs in `docs/branding/`.

## Source and releases

Do not commit credentials, extracted game data, personal character records, raw dumps, installed toolchains or private test reports. Original authors and inherited license notices must remain intact; see [Third-party notices](THIRD_PARTY_NOTICES.md).

User acceptance precedes own-default-branch integration and a versioned Release. Releases come from verified integrated commits, with package/source/SHA256 and download verification. Never replace a published tag or package silently. RC/beta releases retain their prerelease status. A Release does not grant deployment permission. Upstream PRs require a separate explicit request.

GitHub Actions are currently disabled in this private repository. Keep the distinction between local test evidence and workflow status visible.

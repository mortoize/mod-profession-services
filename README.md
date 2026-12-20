<div align="center">

# Mortoize's Profession Services

[![Candidate](https://img.shields.io/badge/candidate-0.1.0--RC1-d7b56d?style=flat)](CHANGELOG.md) [![WoW 3.3.5a](https://img.shields.io/badge/WoW-3.3.5a%20%2F%2012340-76b8e7?style=flat)](compatibility.json) [![C++20](https://img.shields.io/badge/C%2B%2B-20-76b8e7?style=flat)](CONTRIBUTING.md) [![License](https://img.shields.io/badge/license-GPL--2.0--or--later-d7b56d?style=flat)](LICENSE)

[![Validation](https://img.shields.io/badge/local%20validation-51%20native%20%2F%2040%20sanitized-4d8c70?style=flat)](docs/TESTING.md) [![Issues](https://img.shields.io/badge/issues-report%20a%20bug-76b8e7?style=flat)](https://github.com/mortoize/mod-profession-services/issues) [![Buy Me a Coffee](https://img.shields.io/badge/Buy_Me_a_Coffee-support-ffdd00?style=flat&logo=buymeacoffee&logoColor=000)](https://buymeacoffee.com/mortoize)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/branding/logo-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/branding/logo-light.png">
  <img src="docs/branding/logo-light.png" alt="Mortoize's Profession Services: an anvil and recipe book in gold and blue" width="720">
</picture>

**Grand Master professions, your choice of recipes, and a durable record of every request.**

[Documentation](docs/README.md) · [SOAP commands](docs/COMMANDS.md) · [Report an issue](https://github.com/mortoize/mod-profession-services/issues) · [Support development](https://buymeacoffee.com/mortoize)

[Features](#features) · [Quick start](#quick-start) · [Installation](#installation) · [Compatibility](#compatibility) · [Help](#help-and-support)

</div>

## Features

- Raise a player's existing or newly learned profession directly to **450/450, Grand Master**.
- Choose **trainer recipes** or **all compatible recipes** from the loaded Vanilla, TBC and WotLK data.
- Teach all missing recipes separately when the profession is already at pure **450/450**.
- Preserve existing recipes and specializations; optionally select a compatible specialization such as **Gnomish Engineering**.
- Respect native character-level requirements and available primary profession slots. Secondary professions do not consume those slots.
- Restrict execution to verified human players, excluding bot accounts, managed bots and active SelfBots.
- Keep native ordinary profession achievements, with persistent exclusions for service-granted profession realm-first achievements.
- Track requests, cancellation, recovery and committed results through typed JSON receipts.

## Two services

| Service | Result | Requirements |
|---|---|---|
| `boost` | Learn or raise one profession to pure **450/450** with `trainer` or `all` recipes. | Native level requirement; a free primary slot when learning a new primary profession. |
| `recipes-all` | Teach every missing compatible recipe without raising the skill or rank. | An existing, pure **450/450**, Grand Master profession. |

**14 professions:** First Aid, Blacksmithing, Leatherworking, Alchemy, Herbalism, Cooking, Mining, Tailoring, Engineering, Enchanting, Fishing, Skinning, Jewelcrafting and Inscription.

The recipe catalog includes proven trainer, recipe-item, quest and discovery/research sources. Race, class, faction, level, prerequisite and specialization restrictions still apply. The preview lists excluded entries with reasons; gathering professions may have no crafting recipes. Supporting profession abilities are reported separately.

## Quick start

1. Install and configure the module in an isolated server environment using the [installation steps](#installation).
2. Check `profession capabilities --format json`, then inspect the [catalog](docs/COMMANDS.md#capabilities-and-catalog).
3. Preview the intended service, then submit it with a unique request ID. Use the returned plan hash to bind the request to that preview.
4. The player logs in normally. Check the durable status receipt before treating the service as completed.

```text
profession preview boost Testchar --profession engineering --recipes trainer --specialization gnomish --account 9 --format json
profession boost Testchar --profession engineering --recipes trainer --specialization gnomish --account 9 --plan-hash <64-hex> --request-id order-123 --format json
profession status --request-id order-123 --format json
```

These are commands for the core's existing SOAP `executeCommand` interface or server console. In-game commands use a leading `.`. A numeric character GUID can replace the name. See the [complete command reference](docs/COMMANDS.md) for recipe-only service, cancellation, options and receipt fields.

## How execution works

Requests are stored durably and run on the world thread after the player's **next normal human login**. You can queue a request for an online player; normal dispatch does not force a logout. Ownership, character incarnation, permissions, bot identity, catalog and frozen plan are revalidated before mutation.

The profession skill, permanent spell changes, achievement progress, titles, realm-first exclusions and final receipt share one InnoDB transaction. An identical admitted request returns its existing receipt; reusing that request ID for different content is rejected. Only a queued request can be cancelled.

An unresolved commit or unproven rollback is reported for reconciliation. In that exceptional failure path, login is aborted without saving, protecting the uncertain database result from autosave. A timeout is not proof that the service was unused. Read the [operations contract](docs/OPERATIONS.md) before integrating another system.

## Installation

**Server module · original WoW 3.3.5a/build 12340 · C++20 · AzerothCore + mod-playerbots.**

RC version: **0.1.2-RC1**, accepted for integration and publication. This branch requires the paired admission core in compatibility.json. [Releases](https://github.com/mortoize/mod-profession-services/releases) contain accepted versioned source packages, not prebuilt server binaries. Full native player-client acceptance is pending.

1. Place this source tree at `modules/mod-profession-services` in the supported own core fork, alongside the compatible Playerbots module.
2. In your separately authorized deployment procedure, apply the [additive characters migration](data/sql/db-characters/updates/2026_12_15_00_profession_services.sql). It creates four module-owned tables without altering core tables.
3. Configure and rebuild `worldserver` with the usual static module configuration.
4. Review [profession_services.conf.dist](conf/profession_services.conf.dist). The module is **disabled by default**; enable it after the required server acceptance checks.

Default minimum trusted command security is **3**, alongside existing RBAC and target-account protection. Configuration, recovery, catalog reload boundaries and deployment requirements are documented in [Operations](docs/OPERATIONS.md).

## Compatibility

The exact supported own core and Playerbots commits are recorded in [compatibility.json](compatibility.json). The module uses existing native APIs and requires **no core patch**. It does not install an addon, portal or separate HTTP server.

**Validation:** 51 native tests passed; the portable subset of 40 also passed with ASan and UBSan. The badge reports this local evidence, not GitHub Actions status. Actions are disabled in this private repository. Full player-client SOAP/login/relog acceptance, active SelfBot runtime checks and native Player compensation fault injection remain separate. See [Testing and acceptance limits](docs/TESTING.md).

<details>
<summary>For developers: source layout and validation</summary>

| Path | Purpose |
|---|---|
| `src/` | Policy, recipe catalog, native executor, durable store and script registration. |
| `tests/unit/` | Portable planner, parser, achievement policy and execution-coordinator tests. |
| `tests/integration/` | Opt-in native MySQL and real-data catalog checks. |
| `data/sql/` | Additive module-owned schema. |
| `conf/` | Distributed configuration. |
| `docs/` | Command reference, operations, test evidence and versioned visual identity. |

See [Contributing](CONTRIBUTING.md), [Testing](docs/TESTING.md), [Changelog](CHANGELOG.md) and [Visual identity](docs/branding/README.md). Runtime data, credentials, extracted DBCs, raw dumps and private test reports stay outside the source package.

</details>

## Help and support

[Report a reproducible issue](https://github.com/mortoize/mod-profession-services/issues) with module/core/Playerbots versions, steps, and a sanitized command and JSON receipt. See [Support](SUPPORT.md) and [Security reports](SECURITY.md) before sharing sensitive details.

If these tools help you, [Buy Me a Coffee](https://buymeacoffee.com/mortoize) supports their development. Donations are optional.

## Credits and license

Developed and maintained by **Mortoize**. This standalone module and its new artwork use **GPL-2.0-or-later**; see [LICENSE](LICENSE). AzerothCore, Playerbots and their contributors retain their original credits and component terms. See [Third-party notices](THIRD_PARTY_NOTICES.md) for source references and artwork provenance.

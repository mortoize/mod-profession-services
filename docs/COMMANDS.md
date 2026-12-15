# Command reference

[Documentation](README.md) · [Operations](OPERATIONS.md) · [Testing](TESTING.md)

Commands use the existing core SOAP `executeCommand` interface or server console. Prefix them with `.` when used in game. The target accepts a character name or numeric player GUID. Security is derived from the authenticated native context, with a default minimum level of 3 and the existing target-account/RBAC checks.

## Capabilities and catalog

```text
profession capabilities --format json
profession catalog --format json
```

Inspect `enabled`, `databaseReady`, `catalogReady`, `catalogRevision` and `errorCode` before submitting work. The response lists profession keys, skill IDs, primary/secondary classification, native minimum level, catalog entry counts and available specialization keys. Counts describe the catalog; the preview determines the compatible entries for the specific player.

## Preview and boost

```text
profession preview boost Testchar --profession engineering --recipes trainer --specialization gnomish --account 9 --format json
profession boost Testchar --profession engineering --recipes trainer --specialization gnomish --account 9 --plan-hash <64-hex> --request-id order-123 --format json
```

`boost` raises or learns the profession directly to pure **450/450, Grand Master**. The recipe mode is mandatory: `trainer` or `all`. There is no intermediate-rank option. Existing professions need no additional primary slot; learning a new primary profession requires a free native slot. Secondary professions do not consume primary slots.

Preview is read-only and needs no request ID. It returns a `planHash`, the proposed skill state, planned additions, known recipes and exclusions. Supply that exact hash with the mutation to bind it to the preview. If omitted, admission still freezes the resolved owner, character incarnation, catalog and plan before execution.

## All recipes for an existing profession

```text
profession preview recipes-all Testchar --profession engineering --account 9 --format json
profession recipes-all Testchar --profession engineering --account 9 --request-id order-124 --format json
```

`recipes-all` requires an existing profession at pure **450/450** with Grand Master rank. Its recipe mode is always `all`. It does not repair or raise a lower skill, acquire a missing profession or consume another slot. A compatible specialization can also be supplied.

## Options

| Option | Meaning |
|---|---|
| `--profession <key-or-id>` | One of the 14 supported professions below; required. |
| `--recipes trainer\|all` | Required for `boost`; fixed to `all` for `recipes-all`. |
| `--specialization <key>` | Optional compatible choice; omission preserves the existing specialization. Conflicts are rejected. |
| `--account <id>` | Optional expected owner account; recommended for external callers. |
| `--plan-hash <64-hex>` | Optional exact preview hash; recommended for binding an external intent. |
| `--request-id <id>` | Required for mutations; identifies an admitted request within the authenticated principal and realm. Maximum 96 characters, using letters, digits, `-`, `_`, `.`, `:`. |
| `--format json` | JSON output. Other format values are rejected. |

Duplicate/unknown options, control characters, unsupported professions and arbitrary `--rank` or spell selectors are rejected.

| Profession | Key | Skill ID |
|---|---|---:|
| First Aid | `first-aid` | 129 |
| Blacksmithing | `blacksmithing` | 164 |
| Leatherworking | `leatherworking` | 165 |
| Alchemy | `alchemy` | 171 |
| Herbalism | `herbalism` | 182 |
| Cooking | `cooking` | 185 |
| Mining | `mining` | 186 |
| Tailoring | `tailoring` | 197 |
| Engineering | `engineering` | 202 |
| Enchanting | `enchanting` | 333 |
| Fishing | `fishing` | 356 |
| Skinning | `skinning` | 393 |
| Jewelcrafting | `jewelcrafting` | 755 |
| Inscription | `inscription` | 773 |

Specialization keys: Engineering `gnomish` / `goblin`; Blacksmithing `armorsmith` / `weaponsmith` / `swordsmith` / `hammersmith` / `axesmith`; Leatherworking `dragonscale` / `elemental` / `tribal`; Tailoring `mooncloth` / `spellfire` / `shadoweave`; Alchemy `potion` / `elixir` / `transmutation`. Smithing subspecializations include their Weaponsmith parent. Native profession and specialization level requirements still apply.

## Status and cancellation

```text
profession status --request-id order-123 --format json
profession cancel --request-id order-123 --format json
```

These operations resolve requests owned by the authenticated principal in the current realm. Status and queued cancellation remain available when new requests are disabled. Repeating an admitted request with the same payload returns its durable receipt; a different payload receives `REQUEST_ID_CONFLICT`. Only `queued` work can be cancelled. No command automatically replaces a changed frozen plan.

## Read a receipt

| Field | Interpretation |
|---|---|
| `apiVersion`, `moduleVersion` | Interface and implementation identifiers. |
| `jobId`, `requestId`, `realmId` | Durable request identity; a preflight error can have `jobId=0`. |
| `characterGuid`, `accountId`, `birth`, `skillId` | Resolved target, owner, incarnation and profession. |
| `status`, `errorCode` | Typed outcome; queue acceptance is not application completion. |
| `planHash`, `catalogRevision` | Frozen plan and catalog identity. |
| `planned*`, `knownRecipes`, `excluded` | Preview/admission details; these do not claim teaching has already occurred. |
| `learnedSpells`, `learnedRecipes`, `learnedAbilities`, `learnedSpecializations` | Additions confirmed by the committed completion receipt. |
| `grantedAchievements`, `suppressedRealmFirstAchievements` | Native achievement additions and service-related realm-first exclusions. |
| `effectsCommitted` | True for committed `completed` / `no_changes` receipts. |
| `unusedProven` | Explicit proof on an admitted rejected/cancelled/rolled-back failure receipt; never infer it from timeout. |

Execution waits for the next normal human login. Bot/unknown identity, changed ownership, incompatible specialization, insufficient level, missing slots or a changed frozen plan prevent application. An uncertain commit requires reconciliation; see the [recovery contract](OPERATIONS.md#receipts-and-recovery).

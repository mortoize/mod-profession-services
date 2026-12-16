# Operations contract

[Documentation](README.md) · [Commands](COMMANDS.md) · [Testing](TESTING.md)

## Activation and permissions

`ProfessionServices.Enable=0` is the default. Apply the migration to the target characters database during an authorized deployment. The standard AzerothCore DB importer discovers the module's `data/sql/db-characters/updates` migration when the module is compiled in; use that importer before starting the worldserver. The module's runtime does not install its schema. It uses the existing `CharacterDatabaseInfo` and `PlayerbotsDatabaseInfo` settings through its own prepared-statement connections. The schema version is 1; an unknown or missing schema prevents execution.

`ProfessionServices.MinimumSecurity` accepts 2 or 3 and defaults to 3. The trusted realm/account/security context comes from SOAP authentication or the native command source. Arguments cannot replace that authenticated principal. Status reads and cancellation of queued requests remain available while the module is disabled.

`profession capabilities` reports enablement, schema and catalog readiness. Missing or unavailable bot identity data never establishes human eligibility. Connect another service to mutations only after checking capability and catalog health.

## Catalog and eligibility

At startup, the module builds its catalog from loaded trainer, spell, skill-line and item data, plus acquisition tables in the world database. A recipe needs an acquisition record: presence in `item_template` alone is insufficient. The preview lists exclusions individually. Automatic skill abilities and non-recipe entries are not classified as crafting recipes.

Supporting profession abilities have separate `plannedAbilities` / `learnedAbilities` lists. Mutually exclusive specialization branches are not taught together. Existing compatible specializations are preserved; an incompatible selection is rejected without unlearning the existing branch. Recipe spell prerequisites resolve in dependency order; missing or cyclic dependencies remain excluded.

The catalog hash binds sorted, deduplicated acquisition paths. The first version requires a controlled worldserver restart to rebuild the catalog after world-data changes. A queued request bound to an earlier hash is rejected if the catalog changes.

Only a normal human-client session can execute a request. Bot accounts and managed bot identities are excluded, and an attached lifecycle AI also excludes an active SelfBot. Offline checks identify candidates; authoritative human eligibility is established again at login.

## Achievements

Ordinary profession achievements follow the native path. When the service raises a profession to 450, it persists an exclusion for the associated unearned profession realm-first achievements, keyed to the character's GUID and creation time. This uses existing module hooks and does not require a core patch.

If a custom mail/item reward appears in the possible achievement dependency closure, the catalog closes with `ACHIEVEMENT_MAIL_REQUIRES_REVIEW`. This prevents a separate native mail transaction from escaping the module's atomic save. Standard WotLK ordinary profession achievements and title rewards retain their native behavior.

## Queue and execution

An accepted request is stored durably and waits for the next normal human login. An online target can be queued; normal dispatch does not log the player out. If the login state is unsafe for application, the request remains queued for a later login.

Before mutation, the module revalidates the operator's current authority, account ownership, character creation time, human identity, catalog and frozen plan. A changed target or plan is rejected rather than silently replaced. One active request per character and realm is allowed. One active worldserver writer per realm is supported.

The native executor captures the relevant in-memory state, teaches the planned ranks/spells, sets the pure skill to 450/450 when boosting, and verifies the postconditions. Skill, permanent spell changes, achievement/criteria/title changes, realm-first exclusions and the final receipt are written in one InnoDB transaction. It does not invoke a full `Player::SaveToDB` or clear unrelated core dirty state.

## Receipts and recovery

Durable states are `queued`, `applying`, `completed`, `no_changes`, `cancelled`, `rejected` and `failed`. The `reconciling` view denotes an outcome that is not yet proven. Queue acceptance is not completion; transport-level SOAP success is not a substitute for the JSON receipt.

Only `queued` requests can be cancelled. A confirmed cancellation has `unusedProven=true`. A mutation can enter `failed` only after a proven database rollback and in-memory restoration. Database unavailability, an unknown COMMIT, timeout or lost SOAP response alone never proves that a service was unused. Preflight errors with no admitted job are not durable job receipts.

The completion marker is saved with the character effects. After a lost commit acknowledgement, a locking read checks that marker. If the outcome still cannot be established, the module aborts the affected login without saving. It does not overwrite a possibly completed transaction with a failure marker.

At restart, an `applying` marker denotes a transaction that did not persist its completion marker: a committed application would have written `completed` or `no_changes` in the same database transaction. Such requests for the current realm return to `queued`, with an audit event. Already completed requests stay terminal.

Retain `profession_service_jobs`, `profession_service_events` and achievement exclusions for the required idempotency lifetime. Do not reuse a request ID for a different payload. Removing or disabling the module does not refund a service or unlearn a granted profession.

## Release and deployment

The verified feature-branch candidate is presented for user acceptance. Acceptance is followed by integration into the own `main` branch, integrated checks, a versioned private GitHub Release, package/SHA256 verification and download verification. A Release does not authorize deployment. Core, Playerbots, portal and deployment releases are separate units.

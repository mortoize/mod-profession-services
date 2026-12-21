# Changelog

## Unreleased — 0.1.2-RC1 candidate

- Participate in generic character/account admission through queued execution and actual module-pool completion.
- Preserve existing idempotent retry readback and native human/SelfBot checks.
- Require the paired admission core; 42 portable sanitizer and all 55 native cases passed.
- User acceptance, integration and Release remain pending; no deployment is included.

## 0.1.1-RC1 - 2026-12-20

- Keep both module database pools alive through the native keepalive hook.
- Retry failed pre-mutation login reads with bounded backoff and session validation.
- Preserve the existing quarantine rules for uncertain mutation and commit outcomes.
- Verified with 42 portable sanitizer tests and 55 native cases, including real idle-timeout
  keepalive/reconnect checks. Full player-client acceptance remains pending.

## 0.1.0-RC1 - 2026-12-16

First release candidate. Full native player-client acceptance is pending.

### Added

- Standalone server module for 450/450 profession boosts and all-recipes service on existing 450 professions.
- Trainer/all recipe modes, native level/slot constraints and compatible specialization selection.
- Human-only execution after normal login, with bot-account/managed-bot/active-SelfBot exclusion.
- Durable request identity, per-character reservation, cancellation, recovery and typed JSON receipts.
- Atomic skill, permanent spell, achievement/criteria/title, realm-first exclusion and completion persistence.
- 40 portable tests, 7 MySQL integration checks and 4 real-data catalog checks.
- English project documentation, SOAP reference, operations contract, support/contribution/security guidance and original gold/blue visual identity.

### Verification

51 native cases passed with no failures or skipped cases. The portable subset of 40 also passed with ASan and UBSan. See the [complete evidence and acceptance boundary](docs/TESTING.md).

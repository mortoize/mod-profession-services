# Changelog

## 0.1.0-RC1 - development candidate

No versioned Release has been published yet. Full native player-client acceptance is pending.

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

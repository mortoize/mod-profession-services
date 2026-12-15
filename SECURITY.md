# Security reports

Never post database or SOAP passwords, access tokens, account data, complete character databases or raw crash dumps in an issue. Use a minimal synthetic reproduction and sanitized receipts.

If a security-sensitive reproduction needs private exchange, ask the maintainer to arrange a suitable channel before sharing it. Do not assume that repository visibility makes credentials safe to commit.

For uncertain application outcomes, preserve the original request identity and receipts. Do not turn a timeout into an unused-service claim or retry the mutation under a new request ID. See [Recovery](docs/OPERATIONS.md#receipts-and-recovery).

# wfcTTL Documentation

**Single-Cycle Waveform Toolkit**

Coding agents: read [AGENTS.md](../AGENTS.md) first.

## Documents

| Document | Owns |
|----------|------|
| [AGENTS.md](../AGENTS.md) | Hard constraints, pre-release policy, definition of done, pre-finish checks |
| [Architecture Guidelines](ARCHITECTURE_GUIDELINES.md) | Execution contexts, state ownership, boundaries, extension and refactoring rules |
| [Testing Guide](TESTING_GUIDE.md) | Writing and running tests |
| [User Manual](manual/manual.html) | End-user quick guide and manual, shipped as PDF |

## Documentation Rules

- One owner per contract. Link to the owner; do not restate it.
- Cite by stable path and requirement ID.
- Pre-release: no version numbers, revision histories or dates in documents. Git holds history.
- No historical narrative, no conformance matrices.
- No recorded hashes, commit ids or result tables, and no links into `build/` or `artifacts/`.
- Keep static checks, unit tests, builds and hardware measurements distinct.

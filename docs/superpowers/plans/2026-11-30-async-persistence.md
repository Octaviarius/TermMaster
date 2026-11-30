# Asynchronous persistence implementation plan

**Goal:** Remove ordinary settings/session disk writes from the GUI thread while preserving atomic writes and explicit durability boundaries.

**Architecture:** An application-owned, bounded FIFO save queue owns one worker. Only immutable bytes/path or independent file transaction jobs cross threads. Settings owners track revisions; completion updates the persisted baseline without replacing current values. Existing synchronous sync/load/transaction APIs drain earlier queued saves before operating, retaining their durability and rollback contracts.

**Constraints:** Qt 6 Widgets/C++20; no new dependencies, IPC, data format or global singleton. Preserve unknown fields and QSaveFile atomic replacement. Never access widgets or borrowed settings views from workers. Queue errors remain visible and failed owners stay dirty. Final shutdown and workspace/session replacement drain before destruction. Explicit multi-file processor transactions retain their existing synchronous recovery contract.

## Tasks

- [x] Implement and test one bounded ordered worker queue, owner-thread completions, responsive queued work and explicit draining.
- [x] Add revision-aware Settings and Session async requests; test mutation during saves, ordering, failure, synchronous barriers and destruction.
- [x] Route ordinary terminal creation, session save commands and application settings writes through the shared queue. Keep explicit transactional operations on durability barriers.
- [ ] Run affected Release tests, compare terminal creation timings and build Release/Debug. Record limitations and merge the focused feature into dev.

## Review focus

- Old completion must not erase current edits or mark them clean.
- A queued old snapshot must never overwrite a later explicit transaction.
- Failed writes retain current in-memory data and report the file path/cause.
- Switching/destroying document owners must drain without requiring the GUI event loop.
- Queue capacity is bounded; rejected requests leave data dirty and report an error.

Verification status: nine affected Release suites and repeated isolated timing probes passed. Debug compilation completed; final executable linking is blocked by the running Debug application (LNK1168).

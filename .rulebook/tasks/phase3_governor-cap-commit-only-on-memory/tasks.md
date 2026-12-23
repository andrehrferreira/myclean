## 1. Implementation
- [x] 1.1 Step 3 under CPU pressure caps only the CPU; the tree job keeps its class's commit cap; done in 3bd4e75
- [x] 1.2 In a memory shortage step 3 caps the commit; a tree capped in CPU only gets the commit cap before a suspend; done in 3bd4e75
- [x] 1.3 The commit cap is lifted once memory recovers, even while the CPU holds the pressure; done in 3bd4e75 (PressureStatus::memory_shortage, with the 60 s clear hysteresis; memory is then no reason for a step any more)
- [x] 1.4 Minimum headroom 4 GiB instead of 64 MiB, justified in data/governor.toml; done in 3bd4e75
- [x] 1.5 Deploy the new version on the owner's PC and confirm the service is healthy; version 20261223-060943-6cf950f2 active on 2026-12-23, every component ok, release suite 2205 tests without a failure (a first attempt was rolled back: the store's integrity check outlasted the deploy's fixed 120 s wait, which now grows with the database); under CPU pressure at 06:14 the new version capped a build tree at 40 % CPU and left its commit cap at 96 GiB, with no refused commit
- [x] 1.6 Owner decision: whether the owner's export program is spared the priority and EcoQoS steps under CPU pressure; the owner chose Always allow for it in the tray on 2026-12-23
- [x] 1.7 The tray raises a toast only for a suspend or a kill, and none for memory growth; asked by the owner on 2026-12-23, after a test run under CPU pressure raised 88 toasts in 4 minutes

## 2. Tail (docs + tests — check or waive with tailWaiver)
- [x] 2.1 Update or create documentation covering the implementation; governor spec (4 scenarios), docs/architecture.md and data/governor.toml in 3bd4e75
- [x] 2.2 Write tests covering the new behavior; tests/unit/governor (jobs, ladder, pressure) and tests/unit/governing/ladder_test.cpp in 3bd4e75
- [x] 2.3 Run tests and confirm they pass; the pre-commit gate of 3bd4e75 ran the full debug suite: 2206 tests, none failed (those that need elevation are skipped)

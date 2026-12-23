# Proposal: phase3_governor-cap-commit-only-on-memory

## Why
Ladder step 3 (cap_job) capped a tree's commit at its current commit plus 25 % (at least 64 MiB) whatever the reason of the pressure. Under CPU pressure alone, with 33 GiB and more available, trees that grew afterwards were refused memory the machine had: on 2026-12-23 one test tree capped at 1139 MiB had 59 refused commits in 14 minutes (job_memory_limit events), and event 548315 (reason cpu) capped another at 3424 MiB, where test executables ended with std::bad_alloc, STATUS_NO_MEMORY and 0xC0000005.

## What Changes
Step 3 caps only the CPU when only the CPU is short, and the tree keeps its class's commit cap (96 GiB build, 64 GiB test). The commit cap applies only in a memory shortage: as step 3 itself, or as one more step on a tree capped in CPU only, before a suspend. It is lifted once the memory signals were at their exit thresholds for 60 s, even while CPU pressure lasts. The minimum headroom goes from 64 MiB to 4 GiB.

## Impact
- Affected specs: governor (Escalation Ladder), edited in place in .rulebook/archive/2026-11-10-phase3_resource-governor/specs/governor/spec.md
- Affected code: src/core/governor (jobs, ladder, pressure, reason, policy), src/core/governing (executor, job_book, governor), data/governor.toml
- Breaking change: NO
- User benefit: Builds and tests are no longer refused memory the machine has

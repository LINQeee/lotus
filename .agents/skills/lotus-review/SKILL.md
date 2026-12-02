---
name: lotus-review
description: Review Lotus changes by risk, with concrete actionable findings and a brief evidence-based report. Use for code review or re-review of fixes; not for implementation or running checks alone.
---

# Review Lotus

Use the checkout containing this skill; its root is three directories above this folder. Read the applicable `AGENTS.md` if it is not already in context. Review does not authorize implementation edits, commits or publishing. Use temporary files for reproductions; preserve the user's code and existing evidence.

## Scope and risk

Honor the requested files, commits or comparison base. Otherwise inspect `git status --short`, staged and unstaged diff summaries, and relevant untracked files to identify the current task's changes. State the assumed scope. Do not silently include unrelated work, omit new files, or mix a branch comparison with uncommitted changes. Record HEAD and whether the reviewed tree is dirty; inspect affected submodule diffs inside their repositories.

Choose depth by changed behavior and reach, not diff size. Read every in-scope change, then spend investigation effort on the highest risks:

| Risk | Typical change | Review depth |
| --- | --- | --- |
| Low | Prose, formatting, mechanical rename | Check accuracy, references and semantic equivalence; no compiler run without a relevant reason |
| Medium | Local parser/type rule, diagnostic, CLI or script behavior | Trace the contract, callers and affected consumers; check normal, rejected and neighboring cases |
| High | Ownership, buffers, AST sharing, native ABI, LLVM generation, module/scope behavior or CI verification gates | Trace affected lifetimes and cross-component contracts; examine failure paths and whether the checks can detect a regression |

Raise the depth when dependencies reveal a wider impact. This is an investigation priority, not the severity of a finding.

## Investigate selectively

Start with the diff and relevant tests. Use `rg` and focused file ranges to read declarations, callers and analogous code until the contract is clear. Do not read the entire repository, load all documentation, or repeat unchanged context. Follow these paths only when affected:

- Language semantics: lexer → parser/AST → type checker → codegen; source locations, precedence, visibility and diagnostics must agree with the intended behavior.
- Ownership: trace allocation, aliases, last use and cleanup, including reachable failures. AST edges can be shared; check the current node registry and destruction contract before proposing recursive frees. Check buffer sizes at actual input boundaries.
- Native ABI: compare compiler declarations with `lotus-core/lotus.h`, including enum values, layouts and calling conventions. Follow LLVM and library lifetimes through execution.
- Codegen: check resulting behavior in JIT and AOT, not just C compilation or valid LLVM IR. For scripts and CI, follow exit statuses, skipped steps, artifact retention and the revision actually checked.

Use one reviewer by default. On re-review, inspect fixes and their consequences; reopen the wider review only when the solution or risk changed materially.

## Reuse evidence

Read an existing `lotus-verify` `summary.json` before detailed logs. Match its scope, revision, working-tree changes, submodules and environment to the reviewed state. HEAD plus an initial dirty-file list does not identify exact file contents or prove that no edits followed the run. Do not reuse stale results as proof of the current code.

When evidence is missing, use [lotus-verify](../lotus-verify/SKILL.md) for the smallest relevant check or reproduction. Inspect only relevant log excerpts and retain full logs. Broaden checks for a concrete uncovered risk or required project checks, not for a routine review round. Distinguish tests run now, applicable existing results and code inspection. A skipped check or passing suite alone does not establish correctness.

## Findings and report

Report actionable defects introduced or exposed by the change. Before raising one, verify the triggering input or call path, the violated contract and the observable consequence; check whether another layer already guarantees the condition. A reproduction is useful, but a demonstrated code path is sufficient. Keep unresolved material questions separate from confirmed findings.

Each finding needs a short title, a precise file/line link, the trigger and impact, and concise evidence. Point to the smallest relevant changed range where possible. Suggest a correction direction only when it helps; do not write an unsolicited patch. Rank by impact: P0 critical and unconditional, P1 urgent, P2 normal, P3 minor. Do not inflate severity or invent findings to fill a quota. Exclude personal style preferences, hypothetical guards and unrelated pre-existing defects; missing tests are actionable when tied to a concrete unprotected behavior or required check.

Lead with findings ordered by severity. If none are confirmed, say so without claiming the code is bug-free. Follow with a compact scope/risk statement, actual verification with an evidence link, and material limitations or open questions. Use the user's language. Avoid file-by-file recaps, successful log dumps and repeated explanations; include all substantive findings rather than imposing a fixed count.

Documentation updates belong to a separate task unless explicitly included. If needed, leave a brief handoff with changed user-facing behavior, known affected pages and code/test references. Do not audit all docs or block a code-only task on deferred documentation.

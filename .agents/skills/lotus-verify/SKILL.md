---
name: lotus-verify
description: Verify Lotus compiler or runtime changes with existing feature, JIT/AOT, style and CLI checks; report concise results with retained logs. Use when validating a Lotus code change or investigating a failed check.
---

# Verify Lotus

Use the checkout containing this skill. Its root is three directories above this folder. Read the root `AGENTS.md` and the affected diff if they are not already in context. This skill verifies work; it does not authorize unrelated fixes, commits or publishing.

## Choose the checks

Use the smallest selection that exercises the changed behavior while iterating. Before declaring a language change correct, include a real `.lt` example with an expected result or diagnostic and a relevant neighboring case.

| Change | Evidence |
| --- | --- |
| Lexer, parser or types | Valid and rejected programs, expected diagnostics and locations |
| Codegen | Affected feature in JIT and AOT, expected output and LLVM verifier results |
| Ownership or native ABI | Affected lifetime/native cases; compiler and runtime built together |
| CLI | CLI suite, including the changed command's observable effects |
| Instructions or documentation only | Text, links and changed examples; do not build the compiler without a relevant reason |

Read [test options and memory coverage](../../../docs/development/tests.mdx) only when needed. Memory tests instrument the runtime, not all compiler/JIT allocations, and currently require macOS and Clang. A feature pass does not replace required hooks or establish support on another OS.

## Run

From the repository root:

```sh
node scripts/verify.mjs --feature arrays
node scripts/verify.mjs --full
```

Choose one command. `--feature` also accepts a nested feature or `.lt` file relative to the configured `testsDir`. It builds through the existing runner and forces both JIT and AOT. `--full` runs style, all language tests, then CLI tests using the configured compiler. It stops at a failed command and marks the remaining checks as skipped. For CLI-only work, build the affected targets and use the existing CLI command documented in [Contributor workflow](../../../docs/development/workflow.mdx) and [Language tests](../../../docs/development/tests.mdx).

Before running, confirm initialized submodules, runner dependencies and the configured toolchain. The wrapper requires `build: true` in `lotus-test-config.json`. Reuse existing build directories. Do not silently disable checks to fit the environment; report a missing dependency or unsupported check. The wrapper does not replace the build, style or test implementations.

Both modes operate on the working tree. Separate concurrent work into independent checkouts, build directories, runtime outputs and results. Do not claim that a dirty-tree run tested exactly the recorded HEAD.

## Read and report

The command prints the run directory under `tests/.results/verify-*/`. Open `summary.json` first. It records commands, status, exit codes, timings, platform, HEAD and initial working-tree/submodule status. Read only the failed step's relevant log excerpt; `language.log` points to the runner's detailed test logs. Keep the logs after cleanup.

A passed report means only the selected checks passed. `pending`, `running`, `failed` and `skipped` are not passes. Interrupted reports can remain incomplete. After a fix, rerun affected checks; repeat the full suite only when changed dependencies, a new risk or required hooks justify it.

Report the behavior checked, scope, result and a link to the summary. Include the failing command and diagnostic when applicable, plus any unverified conditions. Do not paste complete successful logs or infer correctness solely from compilation. Cleanup only temporary fixtures created for verification, never the evidence or the user's source files.

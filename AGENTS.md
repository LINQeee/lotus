# Working on Lotus

These rules apply across the repository. The author's direct instructions for the current task take priority.
Isolated inconsistencies, unfinished code and bugs are not style precedents.

## Task scope

- Make the smallest complete change. Keep unrelated refactoring and mechanical renames separate from behavior
  changes; do not add abstractions or features for hypothetical future needs.
- Handle feature implementation and documentation as separate tasks. Implementation tasks change code and tests;
  include documentation only when explicitly requested. If both are requested, complete both. Do not load
  documentation-editing instructions for code-only work.
- Preserve the author's uncommitted changes. Change `example/` only on explicit request; use `tests/` or a temporary
  directory for experiments. Do not overwrite the author's working `.lt` files.
- Keep ignore rules in the root `.gitignore`. A submodule has its own root ignore file.
- `lotus-core/` and `tools/lotus-test/` are Git submodules. Commit their changes in their own repositories, then update
  the compiler's commit references. Do not attribute another repository's changes to the current commit.
- Run tools from `PATH`, allowing configuration or environment overrides. Do not hardcode personal paths, IDEs or
  machine architecture. Isolate platform dependencies and state limitations; local checks do not prove support on other OSes.

## Context and token efficiency

- Before editing, read the implementation, header, callers and closest analogues. Start with `rg` and focused ranges;
  expand until the contracts and consequences are clear.
- Read only relevant pages and skills. Do not reread unchanged files or instructions without a reason; refresh affected
  context after another person's edits or a version change.
- Keep tool output to summaries and relevant excerpts. Save large logs to files; inspect failures with surrounding
  diagnostics. Do not hide errors to shorten output.
- Use one agent by default. Add agents only on the author's explicit request or when the applied skill requires them,
  with a specific task and read/write scope. Do not duplicate repository-wide investigation.
- Isolate checkouts, builds, runtime outputs and test results for parallel work. Serialize shared writes;
  a separate branch alone does not isolate working files.
- Save tokens by avoiding repetition, not required checks. Count all attempts and agents per accepted change;
  report token usage only from available measurements, never guesses.
- After two failed fixes based on the same hypothesis, state and test that hypothesis before another edit.
  Remove changes based on a disproven hypothesis.

## Where to find details

Lotus uses C11 and the LLVM C API. `src/main.c` loads the module graph, initializes LLVM and native libraries,
then checks types. `run` executes through JIT, `build` creates a binary, and `check` stops after type checking.

Open only the references relevant to the task:

| Area | Source |
| --- | --- |
| Architecture, compiler stages, AST, modules and ownership | [Compiler map](docs/development/compiler.mdx) |
| Builds, dependencies and platform tools | [Build from source](docs/development/build.mdx) |
| Contributor setup, formatter, IWYU and hooks | [Contributor workflow](docs/development/workflow.mdx) |
| Tests, directives, JIT/AOT, memory harness and logs | [Language tests](docs/development/tests.mdx) |
| CLI, options and runtime paths | [CLI](docs/cli.mdx) |
| Native API and ABI | [Native libraries](docs/development/native.mdx), `lotus-core/lotus.h` |
| Language constructs | Relevant page in `docs/language/` |
| Documentation work | [Maintain the docs](docs/development/documentation.mdx) and the section below |

`src/deprecated_or_experiment_files/` is excluded from active builds; do not use it as a model.

## Code style

- Write simple, direct C consistent with neighboring functions. Prefer small functions, structs, enums, arrays and
  direct calls. Use callbacks, macro generation or new containers only when the current task needs them.
- Follow `.clang-format`: 4 spaces, no tabs, 120-column limit, opening brace on the same line, pointers as `Node *node`.
  Tool versions are in `.clang-format-version` and `.iwyu-version`; do not substitute another formatter.
  Format the affected code only.
- Include required declarations directly, remove unused includes and preserve include order. Mark intentional
  side-effect includes with `IWYU pragma: keep` and a reason. System mappings live in `.iwyu.imp`;
  register new `.c` files in the relevant CMake target.
- Use `camelCase` for functions, variables and fields, `PascalCase` for types, and `UPPER_SNAKE_CASE` for macros and enum
  members. Preserve API exceptions (`LLVMAppendBlock`, `_concat`) and naming families: `parse*`, `new*Node`, `check*`,
  `generate*`, `find*`, `is*`, `typeScope*`.
- Use short domain names: `node`, `type`, `value`, `args`, `fn`, `cg`. Make internal helpers `static`, declare public
  functions in the corresponding `.h`, and use include guards. Use `()` rather than `(void)` for parameterless functions.
- Short conditions and loops may omit braces and fit on one line: `if (!isCurrent(type)) return false;`.
  Use blocks for multiple actions. Use direct `switch` statements for enums; `case ...: return ...;` is fine.
  Keep required `break` statements.
- Declare variables near use and separate logical steps with blank lines. Use `const` for read-only data
  without changing existing signatures in bulk.
- Usually write code comments and messages in English. Explain non-obvious reasons, contracts or limitations;
  do not narrate the code. Do not end code comments with a period. Remove temporary debug prints and commented-out experiments.

For JavaScript:

- Omit statement-ending `;`; retain separators in `for` and account for automatic semicolon insertion.
  Use camelCase and 4-space indentation.
- Prefer arrow functions, omit parentheses for one ordinary parameter, and use implicit `return` for simple expressions.
  Keep methods and constructors as methods, preserving `this` semantics.
- Omit unnecessary parentheses and braces around single statements, retaining those needed for syntax, evaluation order
  or `else` binding. Do not add unnecessary wrappers.

## Validation and memory ownership

- Before adding a guard, identify the invalid value's source, its consequence and any existing check.
  Do not assume a guarantee without tracing the call path.
- Handle real external-operation failures where results are received: file reads, library loading, symbol lookup
  and execution-engine creation.
- Validate source-language errors: syntax, names, types, arguments and `break`/`continue`. Use diagnostics with
  `SourceLocation`; use `exitWithError` for other fatal errors. Do not introduce recovery unless required by the task.
- Check sizes, capacities and allocation arithmetic overflow where input can violate bounds. Dynamic argument,
  variable and loop arrays still require these checks; trace each stage's guarantees into the next.
- Respect meaningful `NULL` values: optional branches, failed lookups or API failures. Do not silently return
  when an internal argument is required to exist.
- Do not duplicate type checks already guaranteed before codegen or hide missing guarantees with `0`, `NULL`
  or a fallback type. Fix the appropriate stage.
- Use existing `mallocSafe`/`reallocSafe` for new allocations when their fatal-on-failure policy fits. They neither
  zero memory nor validate size arithmetic. Initialize fields before reading them and allow room for `\0`.
  Do not use zero-size `reallocSafe` as an implicit free. Do not recheck successful allocations, add allocation wrappers
  or migrate old allocations as unrelated cleanup.
- Define each resource's owner and lifetime. Release temporary data after use, including reachable error paths.
  Never free borrowed data. `free(NULL)` is valid; a destructor accepting `NULL` must check before dereferencing fields.
- AST nodes are tracked in `SourceFile.nodes` and freed individually by `compilationDestroy`. AST edges do not own child
  nodes: a compound-assignment target is reused in its binary expression. Recursive freeing along edges can double-free.
  Keep each `SourceFile` alive while referenced by `SourceLocation`.
- LLVM objects and libraries have separate ownership contracts. Do not unload libraries while JIT code needs their
  functions. See Compiler map for managed runtime values.
- Fix concrete leaks and ownership bugs, including accumulation in loops or repeated calls. Do not add a general resource
  manager, full teardown, pervasive `assert` checks or fallback branches without a task-specific need.
  Do not remove existing checks merely to shorten code.
- Use ASan/UBSan for specific buffer and lifetime risks; state which parts are instrumented. A passing memory harness
  does not prove that the entire compiler is leak-free.

## Language and backend changes

- Trace affected stages: lexer, AST/parser, type checker, codegen and AST printing. Keep `Node base` as the first field
  of concrete nodes, preserve correct casts and pass the correct `SourceLocation`.
- Codegen uses `dataType` set during AST construction and type checking. Do not create a second independent type checker
  in the backend.
- When changing precedence or associativity, check neighboring operators and parentheses. Preserve semantics when refactoring.
- Keep native-interface changes consistent with `NativeType`, `LotusFunctionInfo`, and string/value representations in
  `lotus-core/lotus.h`. Enum order, fields and calling conventions affect ABI.
- Change global lexer/parser state and `cg` only when needed for the task.

## Verification

- Reuse configured builds. Build affected targets; for ABI changes, check the compiler, runtime and relevant native
  libraries together. Commands are in the references above.
- Obtain a minimal reproduction before fixing a bug, then check it and neighboring cases. Add a regression test;
  explain when reproduction is unavailable. Check expected results for new behavior and invalid input for new diagnostics.
- Run selected feature tests while iterating. For codegen, check LLVM verifier results, expected behavior and JIT/AOT;
  for CLI changes, run `node --test scripts/test-cli.mjs`. Compiling C successfully does not prove correct behavior or IR.
- Run `./scripts/style.sh --check` before committing. Preserve hooks: style checks of the staged snapshot before commit
  and outgoing commits before push, followed by all language and CLI tests from the working tree. With partial staging,
  the tree may differ from the commit; do not describe that run as verification of the exact commit.
- Rerun checks after changes to checked code, dependencies, configuration or environment, a failure fix, or a new risk.
  Do not skip required hooks to save tokens.
- Put language tests in `tests/<feature>/`; root `test*.lt` files remain manual examples. Change the runner only for tasks
  requiring runner changes. Do not build a new test framework for a small fix.
- Format tests with 4 spaces, one statement or type field per line, and multiline function, method and block bodies.
  Separate setup from tested actions. Use a single-line test only when layout itself is under test, and explain why
  in a comment. Keep invalid-input tests equally readable.
- Keep test configuration in `lotus-test-config.json` and shell-script settings in `lotus-scripts-config.json`.
  The `CMAKE` environment variable overrides the `cmake` setting; otherwise default to `cmake` from `PATH`.
- For instruction changes, check text, links and diff. For documentation pages, also check MDX and links;
  verify changed examples and commands. No compiler build is required without a relevant code change.

## Review and reporting

- Keep diffs easy to review: one coherent change without unrelated formatting. Do not split a complete fix to meet
  a line limit or shorten code at the expense of clarity.
- Establish the contract, then trace the diff, calls and dependencies. Findings must identify a location, failure scenario
  and consequence. Judge style against project rules. Prioritize semantics, memory ownership and ABI.
- Focus re-reviews on fixes and their consequences. Reopen the full review only for substantial redesign or new risk,
  not to meet a round count.
- Briefly report changed behavior, the reason for the approach, actual checks and limitations. For substantive changes,
  link to 1–3 key locations and explain what to assess; a few sentences suffice for a simple edit.
- When documentation is needed, leave a brief handoff: user-visible changes, affected pages, code references and verified
  examples or tests. Do not audit all docs for the handoff. Mark documentation as remaining work; it does not block
  completion of implementation unless it was in scope.
- Help the reader navigate the diff without retelling every file or step. Do not claim unrun or inconclusive checks passed;
  identify the checked version and environment when they affect the conclusion.

## Commit messages

- Start English subjects with a lowercase verb: `add`, `fix`, `update`, `remove`, `rename`, `refactor`.
  Use `<verb> <what changed>`, without Conventional Commits prefixes, issue numbers or a final period.
  Name the concrete change and preserve identifier casing.
- For substantive changes, add a blank line and body bullets such as `- add ...`, `- update ...`, `- fix ...`.
  Cover behavior, structures, ownership, diagnostics, tests, relevant API/ABI changes and limitations; group related work.
- Include only the commit's contents and checks actually run. Explain meaning instead of listing files.
  A precise subject is enough for a small, single-purpose change.

## Documentation

- `docs/` is the shared source for compiler, lotus-core and lotus-test documentation. Keep READMEs short: purpose and links.
  In documentation tasks, cover compiler and submodule changes using the supplied diff, code and tests.
  Write documentation and user-facing READMEs in English, including headings and captions.
- Identify the page's task and reader before editing. Preserve useful contracts; move details to the appropriate section
  and replace repetition with links. Separate usage from development.
- The home page helps readers choose a section. Quickstart covers OS choice, prerequisites, installation and the first run.
  Keep source checkout, package managers, temporary directories, toolchain setup, JIT, linking and binary distribution
  in dedicated pages. Editor settings serve extension users; builds and publishing serve extension developers.
- Write short, direct sentences. Start with an action, rule or reference table. Do not restate headings, tables or commands
  without new information. Omit boilerplate next-steps sections, implementation tours and lists of absent features.
- State each prerequisite once, beside the action. Put general platform limitations and instability in Current support.
  Separate implemented behavior from plans. Update feature descriptions and examples in documentation tasks.
- Examples must explain behavior, be short, copyable and valid Lotus. Label code blocks and show output when useful.
  An abstract `Example` suffices for general principles; add business scenarios only on request. Do not put an arbitrary
  sample program on the home page. Keep names and terminology consistent.
- Use tables, diagrams and code-to-result examples when they clarify the explanation. Keep color accents restrained and
  consistent, statuses textual, and plain Markdown readable. Avoid ANSI codes, unsupported HTML, decorative diagrams
  or interactivity. Separate examples and warnings; avoid walls of text, excessive emphasis and nested lists.
- Follow the clarity and navigation of [Kotlin](https://kotlinlang.org/docs/home.html),
  [React Learn](https://react.dev/learn) and [Qwik](https://qwik.dev/docs/), adapted to Lotus's scale.
  Do not copy their entire layout or structure.
- Before finishing, remove unhelpful paragraphs and update navigation and links after moves. Run `cd docs && npm run check`;
  verify changed commands and examples separately. Check the browser when appearance changes.
  Do not add a site or dependencies without a separate task.

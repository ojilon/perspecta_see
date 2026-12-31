# perspecta_see — current journey

perspecta_see is being matured as a pure-C11 CLI for understanding C code by
following execution-oriented reading. The current goal is not a file-tree editor:
it is a moderated way to start at an entry point, follow calls, inspect scopes,
and examine data/parameter notes without holding the whole codebase in your head.

Text editing is not in the current scope. The representation should work for
other C codebases too; understanding this repository is a proof of concept, not
a special case.

## Current state — 2026-12-31

Two implementation chunks are landed on the active branch:

- `2225b49` indexes source-order `FlowStep` events, source lines, call links,
  and data/conversion notes.
- `1d0fb20` adds the moderated `walk` and `flow` views, compact `scan`/`show`
  output, conditional-compilation annotations, and safer string/output handling.

The current commands are `walk`, `flow`, `scan`/`map`, `show`, `tokenize`,
`demo`, `--help`, and `--version`. See the [project README](../../README.md) for
build commands and the complete option list.

The views are static and heuristic. They are not a runtime trace, full
preprocessor, type checker, or control-flow graph.

## Start with the current guides

- [Studying codebases](../guides/studying-codebases.md) — a small reading workflow.
- [Code style](../guides/code-style.md) — C11, ownership, and safe `String` use.
- [Error handling](../guides/error-handling.md) — current error propagation.
- [Releases and versioning](../guides/releases-versioning.md) — current version and
  release checks.

## Historical planning archive

The `phase-*.md` files, `practical-addendum.md`, `suggestions-phase1.md`, and
older session logs are retained as journey history. They came from the earlier
structural-mapper rewrite and may describe old commands such as `index`,
`report`, `check`, or `gen`, old box drawings, or an earlier baseline. They are
not the current CLI contract.

In particular, the session
[`2026-12-31-phase-02-06-structural-mapper.md`](sessions/2026-12-31-phase-02-06-structural-mapper.md)
is superseded by
[`2026-12-31-execution-flow-cli.md`](sessions/2026-12-31-execution-flow-cli.md).
Use the current README and guides before following any old phase instructions.

## Working rules for the next chunks

1. Keep the project pure CLI and C11-first.
2. Land small, buildable chunks rather than one large final push.
3. Keep output moderated: bounded lists, aligned source, and no decorative box
   formatting by default.
4. Make uncertainty visible. Do not turn heuristic call/data notes into vague
   claims about exact runtime behavior.
5. Dogfood on this repository and then on other small C projects.
6. End each session with a compiling state and a short session log.

## Next implementation candidates

Improve call resolution and multi-argument data notes, add focused regression
fixtures, and test the reader on more than one C codebase. Full preprocessing,
complete type resolution, IDE integration, GUI, and text editing remain parked
in [the backlog](../ideas/BACKLOG.md).

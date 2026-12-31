# Changelog

## Unreleased

### Execution-flow CLI (current stage)
- Added `walk`: an interactive call-stack view with `next`, `prev`, `into`,
  `back`, source, scope, data, caller, list, goto, and where commands.
- Added `flow`: a depth-limited static call tree with bounded steps, children,
  and source excerpts. `--entry`, `--depth`, `--limit`, `--source`, `--scope`,
  `--data`, and `--calls` control the view.
- Replaced the default box-drawing structural map with moderated text views.
  `scan`/`map` now provide a compact inventory and static reachability list;
  `show` provides aligned source and focused function details.
- Added `FlowStep` execution/reading steps with source lines and token links.
  Steps cover calls, branches, loops, and returns in source order.
- Added call binding/conversion notes and conditional-compilation annotations.
  The UI explicitly labels the result as static analysis, not a runtime trace.
- Added `index_find_function`, with definitions preferred over prototypes.
- Fixed non-NUL-terminated `String` names being printed as C strings.
- Fixed the tokenizer to recognize preprocessor directives after indentation.
- Added `--output` handling for walk reports and clearer source-line errors.
- `demo` now tests source-order steps, aligned source lines, and conditional
  compilation in addition to the foundation and call-linking checks.

### Foundation retained
- C11 modules for `Error`, `File`, `Arena`, `String`, `Vec`, paths, tokens,
  indexing, rendering, and the CLI.
- Arena-owned index storage and NUL-terminated whole-file reads.
- Heuristic entities, scopes, call sites, token output, summaries, and JSON
  schema 2.
- CMake and `build.bat` module discovery.

No stable release has been made yet. The current version string is
`0.1.0-dev`; see `docs/guides/releases-versioning.md` for the release policy.

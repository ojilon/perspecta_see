## Session metadata
- Date: 2026-12-31
- Phase: current execution-flow CLI
- Session: moderated reading views
- Time spent: implementation and verification session

## What I did
- Landed `2225b49` for source-order execution steps, source lines, call links,
  and data/conversion notes.
- Landed `1d0fb20` for `walk`, `flow`, moderated `scan`/`show` views, depth and
  display caps, conditional-compilation annotations, and safe string output.
- Updated the current README, changelog, build reference, and coding guides.
- Added a current session note and labeled the older structural-mapper plan as
  historical.

## What I learned
- A `String` is a slice, not necessarily a C string; printing its data with
  `%s` can expose the rest of a source buffer.
- A static source-order view must say when it is not a runtime trace.
- Depth limits and explicit caps keep navigation usable on a large tree.
- Indented preprocessor directives need the same tokenizer treatment as
  column-zero directives.

## What is next
- Improve call resolution and multi-argument data notes, add focused regression
  fixtures, and test additional C codebases.

## State
- [x] Direct C11 build with warnings treated as errors.
- [x] `demo`, `scan`, `flow`, `show`, and piped `walk` smoke tests.
- [x] JSON parsing and output-file checks.
- [x] AddressSanitizer/UndefinedBehaviorSanitizer smoke tests.
- [ ] CMake and Windows `build.bat` verification (not run in this environment).

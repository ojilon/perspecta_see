# Releases and versioning

## Current version

The executable currently prints `perspecta_see 0.1.0-dev`. The version macro is
defined directly in `src/main.c` as `PERSPECTA_VERSION`.

There is no `VERSION` file, generated `src/version.h`, or `src/version.c` in the
current build. Do not follow the old generated-version instructions.

## Version policy

Semantic versioning is a useful target, but this is still a `0.x` development
project. CLI flags and the JSON layout may change while the tool is maturing.

A reasonable release sequence is:

| Version | Meaning |
| --- | --- |
| `0.1.0` | First usable execution-flow reader with the documented `walk`, `flow`, `scan`/`map`, `show`, `tokenize`, and `demo` commands. |
| `0.2.0` | Later reading/navigation improvements; exact commands should be chosen from demonstrated needs, not promised in advance. |
| `1.0.0` | Stable documented CLI and JSON schema after real-codebase testing. |

The old `report`, `check`, `gen`, and `index` command list is not the current
command set. There is no `index` CLI command; indexing is used by the other
commands.

## Build checks

Use the module-aware build in [../../README.md](../../README.md). CMake and
`build.bat` discover the current sources. A direct Unix build needs every
`src/*/include` directory on the include path.

Before a release:

- Build with `-std=c11 -Wall -Wextra -Wpedantic` and no warnings.
- Run `perspecta demo` and its self-tests.
- Smoke-test `scan`, `flow`, `show`, and piped `walk` commands on `src`.
- Validate `scan src --json` as JSON and check that its schema is intentional.
- Update `CHANGELOG.md` and the version macro together.
- Record any platform that was not actually tested.

An AddressSanitizer/UndefinedBehaviorSanitizer build is useful for development,
but it is not a substitute for testing on each target platform.

## JSON schema

The current JSON output has `"schema": 2` and includes files, entities, and
calls. It is explicitly marked as heuristic. When a field is added, removed, or
retyped, bump the schema integer and update the changelog. Consumers should not
assume that a resolved call is a complete type-checked call graph.

## Release checklist

- [ ] Clean C11 build with warnings enabled.
- [ ] `demo` and CLI smoke tests pass.
- [ ] JSON parses and its schema is documented.
- [ ] README, CHANGELOG, and relevant guides match the commands.
- [ ] Version macro and release notes are updated.
- [ ] Git tag created only after the release contents are verified.

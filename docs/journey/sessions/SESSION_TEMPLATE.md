# Session log template

Copy this file for a new session, for example
`docs/journey/sessions/2026-12-31-execution-flow-cli.md`. Keep each field short:
one or two lines is usually enough. The log is how to resume after a gap.

## Convention

```text
YYYY-MM-DD | current phase or chunk | one-sentence summary

What I did:
- one line
- one line

What I learned:
- one line

What is next:
- the first small step for the next session
```

## Template

```markdown
## Session metadata
- Date: YYYY-MM-DD
- Phase: current chunk or historical phase
- Session: short name
- Time spent: 20 min / 45 min / ...

## What I did
- one line per change, file, or command

## What I learned
- one line per insight, gotcha, or question

## What is next
- one line: the very first step of the next session

## State
- [ ] Direct C11 build or CMake build passes with warnings enabled
- [ ] Relevant CLI smoke test or demo passes
- [ ] Visible result confirmed on screen
- [ ] Session log committed
```

## Example (current CLI)

```markdown
## Session metadata
- Date: 2026-12-31
- Phase: execution-flow CLI
- Session: focused walk verification
- Time spent: 30 min

## What I did
- Built the module layout with the direct C11 compiler command.
- Ran `perspecta flow src --depth 1` and a piped `perspecta walk src` session.

## What I learned
- Depth limits keep the first view small.
- The walk call stack preserves context when entering and leaving a call.

## What is next
- Add one focused regression fixture for call navigation.

## State
- [x] Direct C11 build passes
- [x] CLI smoke tests pass
- [x] Session log committed
```

For historical phase logs, retain the original date and label them as history;
do not rewrite old observations to make them look like current verification.

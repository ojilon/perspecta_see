# Backlog — parked and future ideas

The current scope is a pure-C11 CLI for reading C execution flow. Text editing
is not part of this stage. Keep ideas here when they would distract from the
current small, buildable chunk.

## Next implementation candidates

- Improve name-based call resolution and add regression fixtures for
  cross-file definitions, prototypes, and unresolved calls.
- Extend data notes beyond the current first-argument/first-parameter heuristic
  when the token representation can support it accurately.
- Add focused tests for conditional compilation, scopes, source windows, and
  interactive walk navigation.
- Test the reader on additional small C codebases and record where the
  representation is unclear.

## Parked for later

- Full C preprocessing and macro expansion.
- Complete C type resolution and a full control-flow graph.
- Text editing, an IDE/language server, GUI, or web frontend.
- Incremental or parallel indexing until there is a measured need.
- Binary/DWARF analysis and non-C language support.
- A runtime config file; current configuration is CLI flags only.

## Rule

Write an idea here instead of expanding the current chunk. Port it only after
a small prototype demonstrates a real reading or maintenance need.

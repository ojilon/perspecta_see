# Configuration in perspecta_see

The current tool uses command-line flags only. There is no runtime
`perspecta.cfg` parser yet, and no environment-variable configuration.

## Current flags

Flags are command-specific where that makes sense:

```sh
perspecta scan src --summary
perspecta scan src --json --output index.json
perspecta flow src --entry main --depth 2 --limit 6
perspecta show main src --lines 24
perspecta walk src --entry main
```

Run `perspecta --help` for the complete list. Explicit flags are the only
configuration layer today.

## Build configuration is separate

`build.cfg` is a human-readable reference for the direct compiler layout. It is
not read by CMake or `build.bat`; those build files discover `src/*.c`,
`src/*/*.c`, and `src/*/include` themselves. Do not add a runtime config parser
by mistake while updating build documentation.

## Future configuration

A simple key=value file may be considered later when repeated flags become a
real annoyance. If that happens, parse it without dependencies, keep it small,
and make explicit CLI flags override file defaults. Environment variables can
be considered separately later. Until then, keep configuration out of the
reading workflow.

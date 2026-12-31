## Session metadata
- Date: 2026-11-25
- Phase: 1
- Session: 8 (File_read_chunk body)
- Time spent: 25 min

## What I did
- Implemented `File_read_chunk` in `src/file.c`: `fread` into caller's buffer, set `*out_read`, check `ferror` and capture errno into `err.system_code`.
- Spec: valid args, zero capacity allowed (0 bytes read = success), EOF = success with 0 bytes, outputs initialized on failure.

## What I learned
- `ferror` must be checked after `fread`; errno captured immediately at failure point.

## What is next
- Visible result: read `src/main.c` in 16-byte chunks and print each chunk's size.

## State
- [x] Compiles clean with build.bat / build.sh
- [ ] Visible result confirmed on screen (unused until next session)
- [ ] Session log committed
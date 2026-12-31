## Session metadata
- Date: 2026-11-25
- Phase: 1
- Session: 7 (File_read_chunk signature)
- Time spent: 15 min

## What I did
- Added declaration to `src/file.h`:
  `Error File_read_chunk(File *self, u8 *buffer, usize size, usize *out_read);`
- Confirmed project still compiles (unused declaration is fine).

## What I learned
- An unused declaration compiles cleanly; body comes next session.

## What is next
- Implement `File_read_chunk` body: `fread` into caller's buffer, report bytes read, check `ferror`, capture errno into system_code.

## State
- [x] Compiles clean with build.bat / build.sh
- [ ] Visible result confirmed on screen (header-only)
- [ ] Session log committed
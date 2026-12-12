# Minimal QNX 6.5 headers for the SDK-free build

`build-clang.sh` compiles ShiftDeck's worker and plugin with clang for `armv7-none-eabi`, which has no C library
headers. These files declare only what those sources use. Nothing here is a full header.

Every number and layout carries one of these marks:

- **[Q]** the qcc build of the same sources uses this value or layout: read from the call site in the release package's
  `ShiftDeck/shift-deck-qnx` or `ShiftDeck/libShiftDeck.so` (disassembled; the function and the instruction are named).
- **[C]** clusterhud's `src/port/chs_port.h` or nbtevo-carplay-advanced already uses it on the head unit.
- **[B]** read from the head unit's own libraries (`libc.so.3`, `libm.so.2`, `libsocket.so.3`): an export, its size,
  or a data pattern.
- **[S]** fixed by the C standard, POSIX or the Internet protocols, the same on every system.

Opaque types that are only passed by pointer are declared larger than QNX's (the note says so): more room is harmless,
less would not be.

Functions are declared, never defined, except a few `static inline` helpers that the QNX headers also provide as macros
(byte order, `isfinite`) and `localeconv` (see `locale.h`). `qnx/imports.txt` lists every function the build may import
and the library of the unit that exports it.

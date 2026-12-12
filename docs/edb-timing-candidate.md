# VCC-EDB timing harmonization — development qualification

**Candidate only.** Original main baseline: 09bd55f98c92c81a55174edefaa96378cd4980c8. Most recent fully green qualification: b8e14d7d6d934863a2e27fb6a0c9d7ed19d82e68, [Windows workflow 48915912446](https://github.com/neuroviewalex/VCC-EDB/actions/runs/48915912446). Dual-architecture run 48919051805 passed the complete x86 suite (121 PASS assertions) and the x64 CPU/MMU/timing/DLL tests, but its x64 8 MiB fixture failed the second CD 0. The trace showed the command queue drained while drive/cache ownership remained unchanged at the BASIC prompt. EDB clipboard input now advances on guest scanlines, holding each state for two fields and preserving host throttle; ordinary keyboard and ordinary-profile paste remain unchanged. Expanded tests alternate paced/unpaced fields, inject a host stall and require six CD BENCH/CD 0 round trips without retrying failures. Fresh results pending. Reset follow-up cancels active synthetic keyboard input on soft/hard reset, releases held key/modifiers, restores keyboard layout and preserves the operator's throttle setting. New native tests reset during a held shifted key and ensure queued commands cannot resume. These additional tests are pending.

## Current architecture

EDB uses the exact NTSC-derived 125,284,075 Hz accelerated CPU target: 14,318,180 Hz master clock, 8960 subdivisions, 1024 ticks per accelerated cycle. Integer raster, timer and sample deadlines use rational carry; signed tick credit preserves complete-instruction overshoot and speed transitions. Windows retains its 262-line, 60-field/s raster and 5 us horizontal-sync subdivision; this does not establish full raster equivalence to the macOS emulator. Stock profile retains its legacy scheduler. The EDB host pacer uses QPC rational deadlines, independently of DirectSound. Audio output uses a 100 ms initial reserve, protected hardware write region, absolute byte counters and bounded recovery. Failed device operations can drop host audio buffers without changing guest time.

Both CPU cores isolate implicit stack traffic from cartridge observers. AutoSequence tracks mounted media identity, rejects stale staged requests and defers while the controller is busy. The EDB v15 COMMANDS.DRV compatibility guard recognizes the exact 58-byte dispatch table installation at $7ECB–$7F04, using signature, physical bank and write origin; original RAM writes and legacy POKE commands are preserved. This is a version-specific guard, not a general solution to arbitrary RAM collisions with unnegotiated legacy registers. FD502 validates basic image geometry and protects transfers against abandoned writes, incomplete transfers and drive changes. Soft reset preserves RAM and mounted media while restoring CPU, GIME and MMU execution state.

## Qualification evidence

| Gate | Evidence from green run |
| --- | --- |
| T1 exact clock | 125284077 executed cycles per guest second on both cores (2-cycle instruction overshoot retained as debt) |
| T2 integer scheduler | 128290892800 master ticks, 15720 scanlines and 44100 audio events per guest second |
| T3 CPU | Both MC6809 and HD6309 execute actual guest opcodes; native HD6309 mode tested |
| T4 GIME | 39300/39300 FIRQ deliveries on each core over ten guest seconds |
| T5 audio | 441000 scheduled and buffered PCM samples on each core, no field count errors; physical DirectSound device unavailable |
| T6 host pacing | 120 fields measured in 2.000 seconds per core; 30-minute simulated QPC pacing and jitter tests |
| T7 memory | 1024 physical banks and independent GIME MMU tasks verified; implicit stack isolation and word register reads |
| T8 playlists | Native direct/MPI and guest tests; 128-entry playlists, startup media preservation, repeated CD BENCH/CD 0/SEQ with reversed order |
| T9 FD502 | Actual sector content, failed mount rollback, incomplete transfer abort and write completion |
| T10 reset | Restored reset vector, native-mode and negotiation reset, expanded RAM and mounted sector preservation |
| T11 released EDB | SHA-256-pinned v15-20261210 BOOT, TOOLS and BENCH copies tested in actual x64 Windows emulator at 512 KiB and 8 MiB |

Portable timing tests and both Windows binary builds passed; the x64 guest log contains 121 PASS assertions. Native x86 runtime qualification passed in run 48919051805; the intermittent x64 command failure requires a new dual-architecture run. The qualification executable is separate from packaged binaries and requires an isolated INI; release disk fixtures are disposable copies.

## Outstanding

Physical audio output was explicitly SKIP because the hosted runner lacks a usable DirectSound device. No acoustic/glitch-free playback claim is made. Full cross-platform raster parity, per-bus-cycle timing and exhaustive guest workloads are not established. Star Bridge production regression (T12) and release promotion (T13) are outside the authorized scope. No baseline is promoted.

## Attribution

Brian Holman, VCC Plus 3.9.0 build 82 ([source](https://git.virtualcoco.org/VCCPlus/VCCPlusOSS)), provided the exact NTSC-derived clock specification, master-clock subdivision design and architectural reference for timing, stack isolation and device recovery. The Windows implementation adapts these principles rather than importing the Mac scheduler wholesale.

## Corrective audit R1–R2 (candidate)

INTRO PLAYLIST NOT READY reported; exact local cause not reproduced. Normalize paths and use file identity for aliases; retain existing duplicate index positions with requested-index readback, reject new duplicate imports. Seed an empty FD3 from saved preference or first accessible entry. Preserve unrelated media at startup; explicit playlist Save may seed replacement, failed seed preserves prior media. Manual FD3 changes cancel queued old requests. Fresh qualification required.

R3 stages regular image replacement before ejecting old media and aborts a transfer bound to ejected media. Raw physical floppy replacement remains legacy. R4 prevents timeout-filled WRITE TRACK from reaching disk, rejects out-of-range sector addresses, checks sector I/O positioning and bounds DMK sector metadata. Full track-format parser and multi-sector semantics, physical hardware, GUI-driven qualification and complete guest regression remain outstanding. Fresh CI required.

R1-R2 native direct/MPI tests passed x86 and x64 in run 48925746673; full qualification blocked by companion download HTTP 404. R3-R4 run 48925909875 had a DMK switch-scope compile error, now corrected. Track writer validates complete sector-image track before contiguous write, and bounds DMK stream/IDAM. Full hardware format compatibility remains pending. R5 separates opcode/immediate operand fetch from virtual data reads on both cores; actual guest test executes inside the active watched range. R7 validates returned DirectSound lock segments. R9 release fixtures start without FD3 mount, relying on initialization at both RAM sizes. Packaging fallback uses pinned v2.1.9.36 archive and exact per-file historical SHA-256 identities; no substitution. New full regression pending. Multi-sector semantics, GUI-driven and physical audio tests remain open.

R4: multi-sector read/write continue to subsequent sector and single-sector register retained; add complete valid-format and multi-write media byte checks. R6: debugger field-boundary halt now suppresses raster/FD502/clipboard activity and preserves elapsed executed CPU time; mid-field halt still restarts at a new field, not exact cycle-resume. Add native halt/resume tests. R8: actual production FD502 modal dialog automated for Cancel, remove, reorder, eject and Save with initial mounting; folder-picker/recursive import, actual main application menu routing and interactive Windows remain unqualified. R1 fast path avoids redundant normalization of equal names. All new tests pending fresh CI.

Run 48926375562 x64 compiled; the malformed format regression asserted completion one heartbeat after writing the stream, earlier than the retained five-scanline initial write delay. Corrected tests poll bounded completion (or multi-sector advance), rather than weakening assertions or retrying the command. Fresh CI required.

Run 48926763112: both builds, portable clock and native direct/MPI regression passed, including complete track format, multi-sector write and actual playlist Save/Cancel/reorder/eject. Full guest tests skipped because both pinned release archives were unavailable over HTTP. CI now retrieves companion files from exact previously successful run 48920542279 (artifact retained; per-file hashes mandatory) and EDB disks from release commit b3148f290f3ac1414d69bcb97a940f79b5012c95 (release SHA-256 mandatory). Original URL fallback remains. No binaries or ROMs added to source, no release promotion. New run pending.

Blank persisted INI slots now preserve their original SEQ numbering, with mount error receipts and unchanged current media when explicitly selected. Missing slots are skipped when seeding and displayed in the editor. Added direct/MPI native fixture. Run 48933547165 x86 recovered exact companion archive and released disk tree and reached guest regression; final results pending. Recursive picker remains outstanding.

R8 follow-up: extracted production folder enumeration into shared header and added native filesystem regression for recursive/nonrecursive import, case-insensitive extension, NTFS hardlink identity, deterministic ordering, 255-entry capacity, missing-directory failure and unchanged draft. File metadata is queried once per candidate rather than for each pair; path length/encoding validation precedes duplicate comparisons. Picker UI itself remains unqualified. Fresh Windows tests pending.

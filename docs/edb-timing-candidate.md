# VCC-EDB — accelerated timing and device architecture

The current source is VCC-EDB 2.1.9.39, derived from the owner-approved coordinated development integration at `aa3010d8b8cf127ad8c050fa47eef27c19aedeca`. The December 12 release passed fresh x32 and x64 automated build and guest qualification and is [published](https://github.com/neuroviewalex/VCC-EDB/releases/tag/v2.1.9.39).

## Timing and execution

The accelerated EDB CPU target is 125,284,075 Hz, derived from the 14,318,180 Hz NTSC master clock with 8960 subdivisions and 1024 ticks per accelerated cycle. Integer raster, timer and sample deadlines carry rational remainders; signed tick credit preserves instruction overshoot and speed transitions. Windows retains a 262-line, 60-field/s raster. Stock profiles retain the legacy scheduler. Host pacing uses QPC deadlines independently of DirectSound. Host audio buffering protects the hardware write region, tracks absolute byte counters and has bounded recovery.

Both CPU cores isolate implicit stack traffic and opcode/immediate fetches from cartridge observers. GIME MMU mappings retain 10-bit physical page identities for 8 MiB. Soft reset restores CPU, GIME, MMU and keyboard execution state while preserving RAM and mounted media. Synthetic keyboard input advances on guest fields and is cancelled on reset.

## Disk controller and AutoSequence

FD502 tracks mounted image identity, validates geometry and sector bounds, rejects stale staged requests, defers disk changes while busy and protects incomplete transfers. Multi-sector operations advance through valid sectors. Playlist import supports optional recursion, stable ordering, capacity limits, alias detection and missing-slot preservation. EDB programs should select unique logical volume labels with CD. The compatibility guard recognizes the exact EDB v15 COMMANDS.DRV dispatch table installation at $7ECB–$7F04; it is not a general-purpose solution to arbitrary unnegotiated register collisions.

## Coordinated EDB environment

The portable build includes the matching custom ROMs, keymap and exact [December 12, 2026 EDB v15](https://github.com/neuroviewalex/Enhanced-DOS-BASIC-for-CoCo3/releases/tag/v15-20261212) BOOT, TOOLS and BENCH disks. Star Bridge is a separate application, targeting 8 MiB and HD6309 at 125.28 MHz. The user approved the coordinated x64 development package following gameplay testing on December 12. The [successful dual-architecture qualification](https://github.com/neuroviewalex/VCC-EDB/actions/runs/49056627548) passed clock arithmetic, native x86/x64 binaries, directory import, FD502/MPI, guest CPU/timer/MMU and EDB boot against pinned disk fixtures. Both architectures passed exact 44.1 kHz output-sample deadlines, 735 samples per 60 Hz field, ten-second FIRQ and PCM cadence checks and host pacing. DirectSound physical audio was explicitly skipped because the device was unavailable. This does not imply exhaustive interactive Windows, physical audio, raster parity, native interrupt or Star Bridge restart endurance qualification.

## Attribution

Brian Holman, VCC Plus ([project](https://vccplus.brianholman.com/), [source](https://git.virtualcoco.org/VCCPlus/VCCPlusOSS)), provided the exact NTSC-derived clock specification, master-clock subdivision design and architectural reference for timing, stack isolation and device recovery. The Windows implementation adapts these principles rather than importing the Mac scheduler wholesale.

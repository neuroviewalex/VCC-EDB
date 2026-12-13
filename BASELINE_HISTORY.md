# VCC-EDB baseline history

## 2026-12-12 — published v2.1.9.39

The owner approved the coordinated x64 development package after gameplay testing; its source is `aa3010d8b8cf127ad8c050fa47eef27c19aedeca`. The corresponding v2.1.9.39 release was built and published after automated dual-architecture qualification. The original approved development package, previous releases and source histories remain intact. Rebuilt release binaries are distinct from the owner-tested development binaries; full interactive Star Bridge and physical audio qualification of the rebuilt release remain outstanding.

- Release: [VCC-EDB 2.1.9.39](https://github.com/neuroviewalex/VCC-EDB/releases/tag/v2.1.9.39)
- Immutable release source commit: `90b232f0205f140ffab4f3b5a6a192584089e05c`
- [successful dual-architecture qualification](https://github.com/neuroviewalex/VCC-EDB/actions/runs/49056627548)
- Companion EDB: [v15-20261212](https://github.com/neuroviewalex/Enhanced-DOS-BASIC-for-CoCo3/releases/tag/v15-20261212)

| Release asset | Bytes | SHA-256 |
| --- | ---: | --- |
| vcc-edb-2.1.9.39-release-x32.zip | 12218010 | `1f420db436fba5c56ae41f2e3f089520cd8d5b4f4f7de25a5d866729dfaa2829` |
| vcc-edb-2.1.9.39-release-x64.zip | 12292193 | `6ddf34969ec5879841ff7c2c9466104e16f2fc29388d78503a62df77441b9dd8` |
| sha256sums.txt | 198 | `d4dd860aada6364ed06a187a05689d56ee9ac828610d36721e8c6c7963dc7fa9` |

The previous baseline entries below are historical records.

## 2026-12-03 — v2.1.9.36, authoritative baseline

The project owner explicitly approved v2.1.9.36 as the new authoritative baseline on December 3, 2026 (America/Toronto). It supersedes v2.1.9.35; retain all previous releases and recovery branches. Both native Windows architectures are part of the same baseline.

- Release: [v2.1.9.36](https://github.com/neuroviewalex/VCC-EDB/releases/tag/v2.1.9.36)
- Immutable release source commit: [`85126ad3750461f3f470ee2da5b1674275d515dd`](https://github.com/neuroviewalex/VCC-EDB/commit/85126ad3750461f3f470ee2da5b1674275d515dd)
- Source tree: `dcffcc1dbcf7ee9db04af62632df0a2b10875709`
- Parent baseline v2.1.9.35: `f60f76d71211b293957ac73943d2ed4acf7c6af2`
- [Merged PR #11](https://github.com/neuroviewalex/VCC-EDB/pull/11)

| Release asset | Bytes | SHA-256 |
| --- | ---: | --- |
| VCC-EDB-2.1.9.36-Release-x32.zip | 12073375 | `d79f11cad988a7213f66c83bee3262daff333874542a5b506bb214806037ff42` |
| VCC-EDB-2.1.9.36-Release-x64.zip | 12176473 | `bd20d1757a9c0dd49d53f734aaa769add10d6a6d195d7769f0f9743e2b8f6ffc` |
| SHA256SUMS.txt | 198 | `b52d49303aa4398cdc25e767778fe49596bfc62b316b6db5875d1783b4595d71` |

### Approved changes

FD-502 AutoSequence gains **Add Directory...**, optional recursive scanning, case-insensitive DSK filtering, deterministic append ordering, duplicate path filtering, capacity enforcement and an import summary. Existing file import, Save/Cancel, playlist storage, disk mounting, memory-register protocol, and CD/SEQ behavior are unchanged. Application title, About, executable metadata and INI version identify .36. The unified x86/x64 build system from .35 is retained.

### Verification

- [Candidate build](https://github.com/neuroviewalex/VCC-EDB/actions/runs/47232545936) and [merged main build](https://github.com/neuroviewalex/VCC-EDB/actions/runs/47233100662): both native targets passed compilation, PE architecture checks, executable version checks and companion packaging.
- [Native Windows importer harness](https://github.com/neuroviewalex/VCC-EDB/actions/runs/47232726161): x86 and x64 passed directory scanning, recursion, mixed-case extensions, duplicates, distinct same-name paths, append order, repeated imports, cancellation, scan failure and capacity tests. The harness uses UI stubs, not an interactive folder picker.
- [Publication](https://github.com/neuroviewalex/VCC-EDB/actions/runs/47233168915): passed package integrity and shared companion checks; release assets published.
- 284 of 291 baseline files were unchanged; seven files changed for the approved feature and version synchronization.
- The project owner's baseline approval is recorded separately from automated test results. No independent interactive Windows runtime regression is asserted.

Future modifications must branch from the accepted .36 baseline, retain its predecessors and follow the project preservation protocol. Documentation-only changes on main do not alter the immutable release tag or binaries.

[User help: AutoSequence playlist](docs/AutoSequence-Playlist.md).

## 2026-11-20 — Stage A playlist readback and MPI R3, promoted

The tested R3 source now defines the authoritative opt-in AutoSequence status interface used by EDB v15. The user confirmed a normal EDB boot, status readings of `237, 1, 4` (signature, protocol version, four playlist entries), and successful playlist-aware `CD BACKGROUND`.

### Extended register protocol

Write `$ED` to `$7F02` to activate the readback interface; write `0` to deactivate it. The base address is configurable and defaults to `$7F00`.

| Offset from base | Readback |
| --- | --- |
| +1 | Currently mounted playlist entry (1-based; 0 if none matches) |
| +2 | Playlist entry count |
| +3 | Selection status |
| +4 | Last requested selector |
| +5 | Signature `$ED` |
| +6 | Protocol version `1` |
| +7 | Completion counter |

Legacy `POKE base,0` remains NEXT; nonzero selectors `1..count` select an exact entry. A completed selection is reported only after the corresponding image is mounted, and the disk-controller safe-swap mechanism is preserved.

### MPI corrections through R3

- **R1:** Forward activation writes through base+2 and status reads through base+7.
- **R2:** Export `PakCpuMemoryRead` from `MPI.DLL`, enabling the host read callback to reach the FD-502 module.
- **R3:** Track extended-readback activation independently for each MPI slot, bypass unactivated reads before taking the MPI lock or substituting cartridge bytes for RAM, and clear the gate on reset and cartridge changes.

These repairs keep normal pre-activation RAM reads intact when FD-502 is behind MPI. The original FD-502 write interface and unrelated emulator components were preserved.

### Verified Windows runtime

- `VCC-EDB-StageA-MPI-R3-Win32.zip` (when distributed with this repository).
- SHA-256 `92c7ca10e0de2091df38eb9c9ded2aaf55dfdfc51636c2a978980d71ad955e52`.
- Windows Release build, EDB ROM packaging, ZIP integrity, and `MPI.DLL`/`FD502.DLL` read exports passed automated checks. Actual playlist `CD` behavior was confirmed by the user in VCC.

The README was deliberately left unchanged.

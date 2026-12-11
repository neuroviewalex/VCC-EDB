# EDB timing harmonization — initial development candidate

Base: 09bd55f98c92c81a55174edefaa96378cd4980c8. Reference: Brian Holman's VCC Plus 3.9.0 build 82, https://git.virtualcoco.org/VCCPlus/VCCPlusOSS. Credit Brian for the NTSC-derived exact EDB clock, 8960 subdivision design, and stack-access isolation reference.

This is not a release or a qualified baseline. Retains Windows 60 Hz / 262-line cadence and legacy ordinary-speed scheduler; exact 125284075 Hz is the fast EDB cycle-budget target. The integer slice bridge is not a full master-clock event scheduler. Host performance, instruction-boundary clock changes, GIME parity, PCM continuity, disk transactions and 8 MiB EDB runtime are unqualified. No ROM or disk images changed.

Portable test: g++ -std=c++14 -Wall -Wextra -Werror tests/edbclock_test.cpp -o edbclock_test && ./edbclock_test

Implemented: exact rate constants, turbo isolation, display correction, 64-bit master-tick slice bridge, earliest-event selection, audio rate/debt and bounds corrections, render-lock failure continuity, implicit stack access isolation in both CPU cores, FD502 reset queue cancellation, write-failure detection.

Outstanding: full event scheduler migration, instruction boundary timing, native raster parity, host pacing and audio measurement, transactional stale-request protection, comprehensive WD1793 regression, complete reset qualification, EDB v15 8 MiB runtime. Do not promote without these tests.

Follow-up: restrict exact fast scheduling to the configured EDB profile, maintain draw frame counter, use bounded absolute QPC deadlines with fractional tick carry, reject stale staged AutoSequence requests using a host epoch, and detect short sector writes. Full integration tests remain outstanding.

Playlist follow-up: avoid full INI rewrite and synchronous UI notification on each mount; derive NEXT/PREV from mounted media; clean invalid disk handles and validate basic geometry; complete transfers on heartbeat without fictitious lost-data bytes; retain pending requests until idle; use CPU-aware word reads and all registered watch ranges; clear FD502 and GIME reset state. Native FD502 DLL regression added to x64 CI with disposable images. Direct DLL tests do not replace MPI or EDB boot qualification.

Native x64 test now exercises the same disposable-image suite both directly and via MPI slot 4, including activation/watch routing. Portable exact clock tests are also a CI gate. No EDB boot, application timing or 8 MiB guest execution claim is made based solely on these tests.

Controller follow-up: abort transfers on drive/side switch or motor stop, prevent data-register direction mistakes and active track/sector register rewrites, reject unavailable/protected media before transfer, distinguish index pulse from DRQ, and make index cadence deterministic. Native regression now includes a partial write followed by motor stop and pending playlist switch, verifying both original disks remain intact until a valid write.

Integer deadline pass: EDB profile uses 8960-tick master clock at both guest speeds; timer/audio deadlines use rational period carry; signed tick credit tracks instruction overshoot across speed changes; CPU cores yield after timer/audio/clock register changes. Legacy ordinary-speed scheduler remains intact. 262-line/60 Hz raster and existing scanline cartridge heartbeat deliberately retained; full instruction bus-cycle accuracy and 263-line parity remain unqualified. CPU reset now clears pending debugger instruction, TFM state and HD6309 native timing table; audio reset restores speaker mode and clears cassette cursors after flushing pending tape output. Added rational deadline and instruction-yield regression in portable CI. No guest EDB boot or 8 MiB runtime claim yet.

Raster follow-up: EDB field geometry latched for 262 scheduled lines in all defined screen modes, including correcting the 199-line field's missing blank line. Exact guest audio stream no longer receives legacy synthetic duplicate samples in EDB mode; host DirectSound underrun/continuity remains unqualified. Soft reset initializes MMU, ROM and peripheral state before fetching the reset vector. Debugger physical-page reads reject out-of-range banks. Ordinary display loops retain legacy behavior. Additional field/sample component regression added.

Guest qualification: separate CI-only executable (-q report requires -i disposable INI; not packaged in candidate binaries). Production CPU cores execute real 6809/6309 machine instructions against MPI/FD502, 1024 physical MMU banks, and 60 fields of accelerated guest timing. Separate boot fixture downloads the exact SHA-256-pinned EDB v15-20261210 release disks into a temporary directory, checks the EDB signature and attempts CD BENCH/CD 0. The CD 0 ownership bytes are observations rather than a complete routing qualification. These tests are pending execution; no EDB boot, SEQ or 8 MiB pass is claimed until evidence exists.

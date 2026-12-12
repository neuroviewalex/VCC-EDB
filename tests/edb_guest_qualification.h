// Included only in the separate CI qualification executable.
// Uses production CPU, MMU, scheduler and cartridge entry points.
#include <initializer_list>
#include <cstring>
#include "../edbcommandinstall.h"
extern FILE* EdbWatchTrace;
extern unsigned EdbWatchTraceCount;
static int RunEdbQualification(const char* report)
{
	FILE* out = fopen(report, "w");
	if (!out) return 2;
	bool ok = true;
	auto check = [&](bool pass, const char* name) {
		fprintf(out, "%s %s\n", pass ? "PASS" : "FAIL", name);
		fflush(out);
		ok = ok && pass;
		return pass;
	};
	auto code = [&](std::initializer_list<unsigned char> bytes, int instructions) {
		unsigned short pc = 0x2100;
		for (auto byte : bytes) MemWrite8(byte, pc++);
		CPUForcePC(0x2100);
		for (int i = 0; i < instructions; ++i) CPUExec(1);
	};
	auto store = [&](unsigned short address, unsigned char value) {
		code({0x86,value,0xb7,static_cast<unsigned char>(address>>8),
			static_cast<unsigned char>(address)},2);
	};
	auto loop = [&]() {
		MemWrite8(0x20,0x2100); MemWrite8(0xfe,0x2101);
		CPUForcePC(0x2100);
	};
	auto frames = [&](unsigned n) {
		for (unsigned i=0;i<n;++i) RenderFrame(&EmuState);
	};
	CalibrateThrottle();
	EmuState.RamSize = static_cast<unsigned char>(
		Setting().read("Qualification","RamConfig",3));
	EmuState.OverclockFlag = 1;
	EmuState.DoubleSpeedMultiplyer = 140;
	EmuState.FrameSkip = 1;
	EmuState.CpuType = 1;
	DoHardReset(&EmuState);

	// The real EDB release boot path is separate from destructive RAM probes.
	if (Setting().read("Qualification","Boot",0)) {
		// Exercise the actual guest-timed clipboard path with paced fields.
		// Input state durations are independent of host wall-clock jitter.
		auto pacedFrames = [&](unsigned n) {
			for (unsigned i=0;i<n;++i) {
				StartRender();
				RenderFrame(&EmuState);
				EndRender(1);
				FrameWait();
			}
		};
		auto command = [&](const char* text, unsigned settle) {
			if (!check(!GetPaste(),"previous keyboard input complete")) return false;
			fprintf(out,"COMMAND %s",text); fflush(out);
			const auto throttle=SetSpeedThrottle(QUERY);
			QueueText(text);
			unsigned inputFields=0;
			for (;inputFields<600 && GetPaste();++inputFields)
			{
				// Alternate fast and paced fields. Inject one host stall
				// while a key is held; guest timing must not lose the key.
				if (inputFields==3) Sleep(35);
				if (inputFields%2) pacedFrames(1);
				else frames(1);
			}
			fprintf(out,"MEASURE input fields=%u throttle=%u\n",inputFields,SetSpeedThrottle(QUERY));
			const bool delivered=check(!GetPaste(),"guest keyboard queue drained");
			check(SetSpeedThrottle(QUERY)==throttle,"EDB paste preserves host throttle");
			pacedFrames(settle);
			return delivered;
		};
		EdbWatchTrace=out;
		EdbWatchTraceCount=0;
		auto mounted = [&]() {
			unsigned char entry=0;
			PakCpuMemoryWrite(0xed,0x7f02);
			const bool valid=PakCpuMemoryRead(0x7f01,&entry);
			PakCpuMemoryWrite(0,0x7f02);
			return valid ? static_cast<int>(entry) : -1;
		};
		const int seedIndex=Setting().read("Qualification","SeedIndex",1);
		const int benchIndex=Setting().read("Qualification","BenchIndex",2);
		const int entryBeforeBoot=mounted();
		fprintf(out,"OBSERVE pre-boot mounted=%d\n",entryBeforeBoot);
		check(entryBeforeBoot==seedIndex,"release fixture initially mounts TOOLS");
		pacedFrames(120);
		fprintf(out,"OBSERVE after ROM startup mounted=%d\n",mounted());
		// The released VER.BAS checks ASCII EDB at $6FF8..$6FFA.
		auto booted = [&]() {
			return MemRead8(0x6ff8)==69 && MemRead8(0x6ff9)==68 && MemRead8(0x6ffa)==66;
		};
		if (!booted()) {
			command("DOS\n",180);
			for (unsigned i=0;i<360 && !booted();++i) pacedFrames(1);
		}
		if (check(booted(),"released EDB BOOT signature")) {
			// Give startup time to finish before typing commands. BENCH is
			// present only in the FD3 playlist, not a physical BOOT/TOOLS drive.
			pacedFrames(120);
			// Observe the host mount without changing guest RAM or leaving the
			// negotiated overlay activated after the command has completed.
			auto currentEntry = [&]() {
				unsigned char entry=0, sig=0;
				const bool alreadyActive=PakCpuMemoryRead(0x7f05,&sig) && sig==0xed;
				if (!alreadyActive) PakCpuMemoryWrite(0xed,0x7f02);
				const bool valid=PakCpuMemoryRead(0x7f01,&entry);
				if (!alreadyActive) PakCpuMemoryWrite(0,0x7f02);
				return valid ? static_cast<int>(entry) : -1;
			};
			auto observe = [&](const char* stage) {
				unsigned char sig=0, entry=0, status=0, requested=0, generation=0;
				const bool active=PakCpuMemoryRead(0x7f05,&sig) && sig==0xed;
				if (!active) PakCpuMemoryWrite(0xed,0x7f02);
				PakCpuMemoryRead(0x7f01,&entry);
				PakCpuMemoryRead(0x7f03,&status);
				PakCpuMemoryRead(0x7f04,&requested);
				PakCpuMemoryRead(0x7f07,&generation);
				if (!active) PakCpuMemoryWrite(0,0x7f02);
				fprintf(out,"OBSERVE %s entry=%u status=%u request=%u generation=%u pc=%04x drive=%u route=%u/%u/%u owner=%02x/%02x\n",
					stage,entry,status,requested,generation,CPUGetState().PC,
					MemRead8(2394),MemRead8(0x5d3b),MemRead8(0x5d99),
					MemRead8(0x78ff),MemRead8(0x632a),MemRead8(0x632b));
				fflush(out);
			};
			observe("boot");
			check(currentEntry()==entryBeforeBoot,"boot preserves initial playlist media");
			bool tableIntact=true;
			for(unsigned i=0;i<sizeof(edb::command_table);++i)
				tableIntact=tableIntact && MemRead8(edb::command_table_start+i)==edb::command_table[i];
			check(tableIntact,"released COMMANDS.DRV dispatch table remains byte-exact");
			command("AUTORUN OFF\n",120); observe("autorun-off");
			command("CD BENCH\n",240); observe("cd-bench");
			check(currentEntry()==benchIndex,"released EDB CD BENCH selected playlist entry");
			const unsigned routeA=MemRead8(0x632a), routeB=MemRead8(0x632b);
			fprintf(out,"OBSERVE CD BENCH cache ownership %02x %02x\n",routeA,routeB);
			check(routeA==0xa5 && routeB==0x5a &&
				MemRead8(0x5d3b)==0 && MemRead8(0x5d99)==0 && MemRead8(0x78ff)==0,
				"CD BENCH exposes FD3 with cache relocation ownership");
			command("CD 0\n",240); observe("cd-0");
			check(MemRead8(0x632a)==0 && MemRead8(0x632b)==0 &&
				MemRead8(0x5d3b)==3 && MemRead8(0x5d99)==3 && MemRead8(0x78ff)==3 &&
				currentEntry()==benchIndex,"CD 0 restores D3 cache while preserving mounted BENCH");
			char seqCommand[32];
			sprintf(seqCommand,"SEQ %d\n",seedIndex);
			command(seqCommand,180); observe("seq-seed");
			check(currentEntry()==seedIndex,"released EDB SEQ mounts requested entry");
			// Repeat named navigation after SEQ to catch stale current entries.
			command("CD BENCH\n",240); observe("cd-bench-repeat");
			check(currentEntry()==benchIndex,"repeat CD BENCH after SEQ");
			command("CD 0\n",240); observe("cd-0-repeat");
			check(MemRead8(0x632a)==0 && MemRead8(0x632b)==0 &&
				MemRead8(0x5d3b)==3 && MemRead8(0x5d99)==3 && MemRead8(0x78ff)==3,
				"repeat CD 0 restores D3 cache");
			// Several more round trips; never resend a failed command.
			for(unsigned round=0;round<4;++round) {
				command("CD BENCH\n",240); observe("endurance-cd-bench");
				check(currentEntry()==benchIndex &&
					MemRead8(0x632a)==0xa5 && MemRead8(0x632b)==0x5a &&
					MemRead8(0x5d3b)==0 && MemRead8(0x5d99)==0 && MemRead8(0x78ff)==0,
					"repeated named selection and cache relocation");
				command("CD 0\n",240); observe("endurance-cd-0");
				check(currentEntry()==benchIndex &&
					MemRead8(0x632a)==0 && MemRead8(0x632b)==0 &&
					MemRead8(0x5d3b)==3 && MemRead8(0x5d99)==3 && MemRead8(0x78ff)==3,
					"repeated CD 0 cache restoration");
			}
			fprintf(out,"OBSERVE boot CPU native=%u PC=%04x\n",
				CPUGetState().IsNative6309, CPUGetState().PC);
		}
		EdbWatchTrace=nullptr;
		fclose(out);
		timeEndPeriod(1);
		return ok ? 0 : 1;
	}

	// Run the same instruction and physical-bank tests on both CPU cores.
	for (unsigned cpu=0;cpu<2;++cpu) {
		EmuState.CpuType=static_cast<unsigned char>(cpu);
		DoHardReset(&EmuState);
		SetMapType(1);
		// Activate AutoSequence only through genuine guest opcodes.
		MemWrite8(0,0x7f05);
		code({0x10,0xce,0x7f,0x03,0x86,0xed,0x34,0x02},3); // LDS/LDA/PSHS A
		unsigned char signature=0;
		check(!PakCpuMemoryRead(0x7f05,&signature),"implicit stack store does not activate AutoSequence");
		store(0x7f02,0xed);
		code({0xfc,0x7f,0x05,0xfd,0x62,0x00},2); // LDD/STD
		check(MemRead16(0x6200)==0xed01,"guest word read of AutoSequence signature/version");
		MemWrite8(0x86,0x7f05); MemWrite8(0x39,0x7f06);
		MemWrite8(0x12,0x7f07);
		CPUForcePC(0x7f05); CPUExec(1);
		check(CPUGetState().PC==0x7f07,"opcode and operand fetch bypass active AutoSequence");
		CPUExec(1);
		check(CPUGetState().PC==0x7f08,"opcode fetch at end of overlay reads underlying RAM");
		// Execute a subsequent normal instruction to prove immediate data.
		code({0xb7,0x62,0x03},1);
		check(MemRead8(0x6203)==0x39,"immediate operand fetch reads RAM, not protocol version");
		// Exercise the actual host->MPI->FD502 watch path from CPU stores.
		for(unsigned entry=1;entry<=2;++entry) {
			store(0x7f00,static_cast<unsigned char>(entry));
			PakTimer();
			code({0xfc,0x7f,0x01,0xfd,0x62,0x00,0xb6,0x7f,0x03,0xb7,0x62,0x02},4);
			check(MemRead8(0x6200)==entry && MemRead8(0x6202)==2,
				"guest playlist selection and receipt");
			store(0xff40,0x48); store(0xff49,0); store(0xff4a,1); store(0xff48,0x80);
			code({0x8e,0x64,0x00,0xc6,0x00,0xb6,0xff,0x4b,0xa7,0x80,0x5a,0x26,0xf8,0x20,0xfe},0);
			CPUExec(5000); PakTimer();
			bool identical=true;
			for(unsigned i=0;i<256;++i)
				identical=identical && MemRead8(static_cast<unsigned short>(0x6400+i))==(entry==1?0x31:0x42);
			check(identical,"guest WD1793 read all 256 sector bytes");
		}
		store(0x7f02,0);
		store(0xff40,0);
		// The real command-table installer must never emit cartridge writes,
		// even when values 102 and 126 are valid playlist entries.
		store(0x7f00,1); PakTimer();
		store(0x7f02,0xed);
		unsigned char generation=0, current=0;
		PakCpuMemoryRead(0x7f07,&generation);
		store(0x7f02,0);
		MemWrite8(0x45,0x6ff8); MemWrite8(0x44,0x6ff9); MemWrite8(0x42,0x6ffa);
		for(unsigned i=0;i<sizeof(edb::command_table);++i) {
			store(edb::command_table_start+i,edb::command_table[i]);
			PakTimer();
		}
		bool exact=true;
		for(unsigned i=0;i<sizeof(edb::command_table);++i)
			exact=exact && MemRead8(edb::command_table_start+i)==edb::command_table[i];
		check(exact,"COMMANDS.DRV table installed without changing bytes");
		PakCpuMemoryWrite(0xed,0x7f02);
		unsigned char after=0;
		PakCpuMemoryRead(0x7f07,&after); PakCpuMemoryRead(0x7f01,&current);
		check(after==generation && current==1,"installer never enqueues legacy playlist requests");
		PakCpuMemoryWrite(0,0x7f02);
		store(0x7f00,102); PakTimer();
		PakCpuMemoryWrite(0xed,0x7f02);
		PakCpuMemoryRead(0x7f01,&current);
		check(current==102,"ordinary legacy selection 102 remains functional");
		PakCpuMemoryWrite(0,0x7f02);
		store(0x7f01,126); PakTimer();
		PakCpuMemoryWrite(0xed,0x7f02);
		PakCpuMemoryRead(0x7f01,&current);
		check(current==101,"legacy previous accepts original nonzero data");
		PakCpuMemoryWrite(0,0x7f02);
		// 10-bit MMU bank mapping, using actual guest writes through GIME.
		// Code stays in bank 57; data is at offset $1000, never overwriting it.
		store(0xff90,0x40); store(0xff91,0);
		bool bankWrites=true;
		for(unsigned bank=0;bank<1024;++bank) {
			store(0xff9b,static_cast<unsigned char>((bank>>8)<<4));
			store(0xffa2,static_cast<unsigned char>(bank));
			store(0x5000,static_cast<unsigned char>(bank));
			store(0x5001,static_cast<unsigned char>((bank>>8)^0xa5));
			bankWrites=bankWrites && GetMem(bank*8192+0x1000)==(bank&255)
				&& GetMem(bank*8192+0x1001)==((bank>>8)^0xa5);
		}
		check(bankWrites,"1024 physical banks written through guest MMU");
		bool isolated=true;
		for(unsigned bank=0;bank<1024;++bank) {
			store(0xff9b,static_cast<unsigned char>((bank>>8)<<4));
			store(0xffa2,static_cast<unsigned char>(bank));
			code({0xfc,0x50,0x00,0xfd,0x62,0x00},2);
			isolated=isolated && MemRead8(0x6200)==(bank&255)
				&& MemRead8(0x6201)==((bank>>8)^0xa5);
		}
		check(isolated,"1024 physical banks read back without aliasing");
		// Independently map the same logical page in the two GIME tasks.
		store(0xff91,0);
		store(0xff9b,0); store(0xffa2,100);
		store(0xff9b,0x20); store(0xffaa,188); // task 1 bank 700
		store(0xff91,1);
		code({0xfc,0x50,0x00,0xfd,0x62,0x00},2);
		check(MemRead16(0x6200)==0xbca7,"task 1 high-bank read");
		store(0xff91,0);
		code({0xfc,0x50,0x00,0xfd,0x62,0x00},2);
		check(MemRead16(0x6200)==0x64a5,"task 0 mapping preserved");
		store(0xff90,0);
		store(0xff9b,0);
		if (cpu==1) {
			code({0x11,0x3d,0x01},1); // LDMD #1
			check(CPUGetState().IsNative6309,"HD6309 native mode via LDMD");
		}
		store(0xffd9,0);
		check(EmuState.CPUCurrentSpeed>125.284 && EmuState.CPUCurrentSpeed<125.285,
			"guest double-speed exact EDB profile");
		loop();
		EdbQualification={};
		frames(60);
		fprintf(out,"MEASURE cpu=%u ticks=%llu cycles=%llu audio=%llu lines=%llu\n",
			cpu,EdbQualification.ticks,EdbQualification.cycles,EdbQualification.audioEvents,EdbQualification.lines);
		check(EdbQualification.lines==60*262,"60 fixed 262-line fields");
		check(EdbQualification.ticks==edbclock::tick_hz,"exact guest master ticks per 60 fields");
		check(EdbQualification.cycles>=edbclock::cpu_hz-4 &&
			EdbQualification.cycles<=edbclock::cpu_hz+4,"executed guest cycles at EDB speed");
		check(EdbQualification.audioEvents==44100,"exact 44.1 kHz guest sample deadlines");
		check(EdbQualification.audioSamples==44100 && EdbQualification.audioFieldErrors==0,
			"actual guest audio buffer receives exactly 735 samples per field");
		// Halt at a field boundary. No host pause may advance guest
		// scanlines, PCM samples, or pending AutoSequence requests.
		EmuState.Debugger.Halt();
		PakCpuMemoryWrite(0xed,0x7f02);
		PakCpuMemoryWrite(1,0x7f00);
		EdbQualification={}; frames(4);
		unsigned char pausedStatus=0;
		PakCpuMemoryRead(0x7f03,&pausedStatus);
		check(EdbQualification.ticks==0 && EdbQualification.lines==0 &&
			EdbQualification.audioEvents==0 && pausedStatus==1,
			"halt freezes guest time and FD502 pending request");
		EmuState.Debugger.QueueRun();
		frames(1); // debugger consumes the queued run, no guest field yet
		check(!EmuState.Debugger.IsHalted(),"debugger resume command processed");
		EdbQualification={}; frames(1);
		PakCpuMemoryRead(0x7f03,&pausedStatus);
		check(EdbQualification.lines==262 && EdbQualification.audioEvents==735 &&
			pausedStatus==2,"resume restores field cadence and services request");
		PakCpuMemoryWrite(0,0x7f02);
		store(0xff96,1);
		check(EmuState.CPUCurrentSpeed>125.284 && EmuState.CPUCurrentSpeed<125.285,
			"EDB immune to extra turbo multiplier");
		// Install a disposable in-RAM FIRQ handler and a vector in the
		// private loaded ROM buffer (never modify the ROM image on disk).
		MemWrite8(0,0x6204);
		const unsigned char handler[]={0x7c,0x62,0x04,0xb6,0xff,0x93,0x3b};
		for(unsigned i=0;i<sizeof(handler);++i) MemWrite8(handler[i],static_cast<unsigned short>(0x2300+i));
		auto* rom=Getint_rom_pointer();
		const auto oldHi=rom[0x7ff6], oldLo=rom[0x7ff7];
		rom[0x7ff6]=0x23; rom[0x7ff7]=0x00;
		store(0xff90,0x10); // global FIRQ enable
		store(0xff91,0); // horizontal timer source
		store(0xff94,0); store(0xff95,3); // four scanlines
		store(0xff93,0x20);
		code({0x10,0xce,0x7e,0x00,0x1c,0xbf},2); // LDS / ANDCC
		loop(); EdbQualification={}; frames(1);
		fprintf(out,"MEASURE cpu=%u firq-events=%llu handler-count=%u\n",
			cpu,EdbQualification.timerEvents,MemRead8(0x6204));
		check(EdbQualification.timerEvents==65 && MemRead8(0x6204)==65,
			"GIME FIRQ delivered and acknowledged by real guest handler");
		// Ten seconds of concurrent guest FIRQ, raster and PCM scheduling.
		// Use a 16-bit interrupt count; retain the timer's fractional phase.
		const unsigned char longHandler[]={0x7c,0x62,0x05,0x26,0x03,
			0x7c,0x62,0x04,0xb6,0xff,0x93,0x3b};
		for(unsigned i=0;i<sizeof(longHandler);++i)
			MemWrite8(longHandler[i],static_cast<unsigned short>(0x2300+i));
		MemWrite16(0,0x6204);
		EdbQualification={}; frames(600);
		fprintf(out,"MEASURE endurance cpu=%u ticks=%llu cycles=%llu firq=%llu handled=%u audio=%llu buffered=%llu field-errors=%llu\n",
			cpu,EdbQualification.ticks,EdbQualification.cycles,EdbQualification.timerEvents,
			MemRead16(0x6204),EdbQualification.audioEvents,EdbQualification.audioSamples,
			EdbQualification.audioFieldErrors);
		check(EdbQualification.ticks==10*edbclock::tick_hz &&
			EdbQualification.lines==600*262,"ten-second master/raster endurance");
		check(EdbQualification.timerEvents==39300 && MemRead16(0x6204)==39300,
			"ten-second FIRQ endurance without missed acknowledgements");
		check(EdbQualification.audioEvents==441000 && EdbQualification.audioSamples==441000 &&
			EdbQualification.audioFieldErrors==0,"ten-second guest PCM cadence without missing/duplicate samples");
		code({0x1a,0x50},1); store(0xff93,0);
		rom[0x7ff6]=oldHi; rom[0x7ff7]=oldLo;
		// Switch speed inside a scheduled CPU slice, rather than through
		// a host-side speed setter. The store causes an instruction yield.
		code({0x86,0,0xb7,0xff,0xd8,0x20,0xfe},0);
		frames(1);
		check(EmuState.CPUCurrentSpeed>0.8948 && EmuState.CPUCurrentSpeed<0.8950,
			"guest instruction-boundary return to slow CPU speed");
		EdbQualification={}; frames(1);
		check(EdbQualification.cycles>=14910 && EdbQualification.cycles<=14920,
			"stock-speed cycle budget in EDB profile");
		// Host-paced execution uses the actual QPC wait loop, independent of
		// sound hardware. Report the measurement even on a loaded CI host.
		CalibrateThrottle();
		LARGE_INTEGER freq{},start{},end{};
		QueryPerformanceFrequency(&freq);
		QueryPerformanceCounter(&start);
		EdbQualification={};
		for(unsigned field=0;field<120;++field) {
			StartRender(); frames(1); EndRender(1); FrameWait();
		}
		QueryPerformanceCounter(&end);
		timeEndPeriod(1);
		const double seconds=static_cast<double>(end.QuadPart-start.QuadPart)/freq.QuadPart;
		fprintf(out,"MEASURE host pacing cpu=%u fields=120 seconds=%.6f\n",cpu,seconds);
		check(seconds>=1.99,"host pacing does not run ahead of guest time");
		check(EdbQualification.ticks==2*edbclock::tick_hz &&
			EdbQualification.audioSamples==88200,"host-paced guest time and sample count");
		// Soft reset preserves expanded RAM and mounted disk identity.
		const auto physicalBefore=GetMem(700*8192+0x1000);
		PakCpuMemoryWrite(0xed,0x7f02);
		unsigned char mountedBefore=0;
		PakCpuMemoryRead(0x7f01,&mountedBefore);
		PakCpuMemoryWrite(0,0x7f02);
		// Reset in the middle of a shifted synthetic key-down. No stale
		// key or command tail may survive into the reset execution context.
		const auto throttleBefore=SetSpeedThrottle(QUERY);
		const auto keyboardIdle=vccKeyboardGetScan(0)&0x7f;
		QueueText("CD BENCH\n");
		for(unsigned line=0;line<524;++line) AdvanceGuestPasteLine();
		check(GetPaste() && (vccKeyboardGetScan(0)&0x7f)!=keyboardIdle,
			"reset fixture has a synthetic key held");
		SoftReset();
		check(!GetPaste() && SetSpeedThrottle(QUERY)==throttleBefore &&
			(vccKeyboardGetScan(0)&0x7f)==keyboardIdle,
			"soft reset cancels queued input and releases held synthetic keys");
		for(unsigned line=0;line<6*262;++line) AdvanceGuestPasteLine();
		check(!GetPaste() && (vccKeyboardGetScan(0)&0x7f)==keyboardIdle,
			"cancelled command cannot resume after reset");
		check(CPUGetState().PC==MemRead16(0xfffe),"soft reset fetches restored ROM reset vector");
		check(GetMem(700*8192+0x1000)==physicalBefore,"soft reset preserves expanded physical RAM");
		check(!CPUGetState().IsNative6309,"reset clears native CPU mode");
		check(!PakCpuMemoryRead(0x7f05,&signature),"reset clears extended AutoSequence activation");
		PakCpuMemoryWrite(0xed,0x7f02);
		unsigned char mountedAfter=0;
		check(PakCpuMemoryRead(0x7f01,&mountedAfter) && mountedAfter==mountedBefore &&
			mountedBefore!=0,"soft reset preserves mounted playlist media");
		PakCpuMemoryWrite(0,0x7f02);
		// Verify the actual sector after reset, not just a cached playlist index.
		PakWritePort(0x7f,0xff);
		PakWritePort(0x40,0x48); PakWritePort(0x49,0);
		PakWritePort(0x4a,1); PakWritePort(0x48,0x80);
		bool sameSector=true;
		const unsigned expected=mountedBefore==1?0x31:mountedBefore==2?0x42:mountedBefore;
		for(unsigned i=0;i<256;++i)
			sameSector=sameSector && PakReadPort(0x4b)==expected;
		PakTimer(); PakWritePort(0x40,0);
		check(sameSector,"soft reset preserves actual mounted sector bytes");
		QueueText("SEQ 1\n");
		for(unsigned line=0;line<524;++line) AdvanceGuestPasteLine();
		check(GetPaste(),"hard reset fixture has queued input");
		DoHardReset(&EmuState);
		check(!GetPaste() && (vccKeyboardGetScan(0)&0x7f)==keyboardIdle,
			"hard reset cancels pending synthetic input");
	}
	// Test the real DirectSound backend when a playback endpoint exists.
	// A headless runner without one is explicitly SKIP, never PASS.
	HWND audioWindow=CreateWindowExA(0,"STATIC","EDB qualification",
		WS_POPUP,0,0,32,32,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
	if (!audioWindow || SoundInit(audioWindow,nullptr,3)!=0)
	{
		fprintf(out,"SKIP DirectSound device unavailable; physical audio remains unqualified\n");
	}
	else
	{
		EmuState.Throttle=1;
		unsigned long long before=0,drops=0,recoveries=0;
		GetEdbAudioQualification(before,drops,recoveries);
		unsigned int samples[AUDIO_RATE/60]{};
		for (unsigned i=0;i<120;++i)
		{
			StartRender();
			FlushAudioBuffer(samples,sizeof(samples));
			EndRender(1); FrameWait();
		}
		unsigned long long after=0,afterDrops=0,afterRecoveries=0;
		GetEdbAudioQualification(after,afterDrops,afterRecoveries);
		fprintf(out,"MEASURE DirectSound submitted=%llu dropped=%llu recovery=%llu\n",
			after-before,afterDrops-drops,afterRecoveries-recoveries);
		check(after>before,"DirectSound accepts native PCM buffers");
		PauseAudio(true); ResetAudio(); PauseAudio(false);
		EmuState.Throttle=0; FlushAudioBuffer(samples,sizeof(samples));
		EmuState.Throttle=1; FlushAudioBuffer(samples,sizeof(samples));
		GetEdbAudioQualification(before,drops,recoveries);
		for(unsigned i=0;i<30;++i)
		{
			StartRender(); FlushAudioBuffer(samples,sizeof(samples)); EndRender(1); FrameWait();
		}
		GetEdbAudioQualification(after,afterDrops,afterRecoveries);
		check(after>before,"DirectSound accepts PCM after reset/pause/unthrottled transition");
	}
	SoundDeInit();
	if(audioWindow) DestroyWindow(audioWindow);
	fclose(out);
	timeEndPeriod(1);
	return ok ? 0 : 1;
}

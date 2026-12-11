// Included only in the separate CI qualification executable.
// Uses production CPU, MMU, scheduler and cartridge entry points.
#include <initializer_list>
#include <cstring>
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
	EmuState.RamSize = 3;
	EmuState.OverclockFlag = 1;
	EmuState.DoubleSpeedMultiplyer = 140;
	EmuState.FrameSkip = 1;
	EmuState.CpuType = 1;
	DoHardReset(&EmuState);

	// The real EDB release boot path is separate from destructive RAM probes.
	if (Setting().read("Qualification","Boot",0)) {
		frames(120);
		// The released VER.BAS checks ASCII EDB at $6FF8..$6FFA.
		auto booted = [&]() {
			return MemRead8(0x6ff8)==69 && MemRead8(0x6ff9)==68 && MemRead8(0x6ffa)==66;
		};
		if (!booted()) {
			QueueText("DOS\n");
			for (unsigned i=0;i<360 && !booted();++i) frames(1);
		}
		if (check(booted(),"released EDB BOOT signature")) {
			// Give startup time to finish before typing commands. BENCH is
			// present only in the FD3 playlist, not a physical BOOT/TOOLS drive.
			frames(120);
			QueueText("AUTORUN OFF\n"); frames(120);
			QueueText("CD BENCH\n"); frames(240);
			unsigned char entry=0;
			const bool selected=PakCpuMemoryRead(0x7f01,&entry) && entry==1;
			check(selected,"released EDB CD BENCH selected playlist entry");
			const unsigned routeA=MemRead8(0x632a), routeB=MemRead8(0x632b);
			fprintf(out,"OBSERVE CD BENCH cache ownership %02x %02x\n",routeA,routeB);
			QueueText("CD 0\n"); frames(180);
			fprintf(out,"OBSERVE CD 0 cache ownership %02x %02x\n",
				MemRead8(0x632a),MemRead8(0x632b));
			// Native signature alone cannot certify return to the DOS prompt.
			// Preserve the actual display for inspection.
			fprintf(out,"OBSERVE boot CPU native=%u PC=%04x\n",
				CPUGetState().IsNative6309, CPUGetState().PC);
		}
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
		check(EdbQualification.ticks>=edbclock::tick_hz-1 &&
			EdbQualification.ticks<=edbclock::tick_hz+1,"guest master ticks per 60 fields");
		check(EdbQualification.cycles>=edbclock::cpu_hz-4 &&
			EdbQualification.cycles<=edbclock::cpu_hz+4,"executed guest cycles at EDB speed");
		check(EdbQualification.audioEvents>=44099 && EdbQualification.audioEvents<=44100,
			"44.1 kHz guest sample deadlines");
		store(0xffd8,0);
		check(EmuState.CPUCurrentSpeed>0.8948 && EmuState.CPUCurrentSpeed<0.8950,
			"guest return to slow CPU speed");
		SoftReset();
		check(!CPUGetState().IsNative6309,"reset clears native CPU mode");
		check(!PakCpuMemoryRead(0x7f05,&signature),"reset clears extended AutoSequence activation");
	}
	fclose(out);
	timeEndPeriod(1);
	return ok ? 0 : 1;
}

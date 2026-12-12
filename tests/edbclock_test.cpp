#include "../edbclock.h"
#include "../edbcommandinstall.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main() {
    using namespace edbclock;
    static_assert(effective_multiplier(true,true,140,2)==140, "EDB turbo isolation");
    static_assert(effective_multiplier(false,true,140,2)==1, "slow restoration");
    static_assert(effective_multiplier(true,false,140,2)==4, "ordinary turbo");
    static_assert(effective_multiplier(true,true,30,2)==60, "ordinary overclock");
    SliceClock clock;
    assert(clock.cycles(1e9)==125284075.0);
    clock.reset();
    double sum=0;
    const double line=1e9/(60.0*262.0);
    for(int i=0;i<60*262;++i) {
        sum+=clock.cycles(line-5000.0);
        sum+=clock.cycles(5000.0);
    }
    assert(std::abs(sum-125284075.0)<=1.0/1024.0);
    clock.reset(); sum=0;
    for(int i=0;i<44100;++i) sum+=clock.cycles(1e9/44100.0);
    assert(std::abs(sum-125284075.0)<=1.0/1024.0);
    clock.reset(); assert(clock.cycles(0)==0); assert(clock.cycles(1e9)==125284075.0);
    static_assert(trailing_blank(11,25,192,22)==5, "192-line field");
    static_assert(trailing_blank(14,19,199,21)==2, "199-line field");
    static_assert(trailing_blank(11,8,225,6)==5, "225-line field");
    // 60 complete fields must generate exactly 44,100 scheduled samples.
    Deadline rasterAudio;
    rasterAudio.arm(tick_hz,44100);
    RasterClock fieldClock;
    Tick totalTicks=0, syncTicks=0;
    unsigned samples=0;
    for(unsigned frame=0;frame<60;++frame) {
        for(unsigned lineNo=0;lineNo<field_lines;++lineNo) {
            const auto slice=fieldClock.next();
            auto remaining=slice.active+slice.sync;
            totalTicks+=remaining;
            syncTicks+=slice.sync;
            while (remaining >= rasterAudio.remaining()) {
                remaining -= rasterAudio.remaining();
                rasterAudio.advance(rasterAudio.remaining());
                assert(rasterAudio.due());
                rasterAudio.reload();
                ++samples;
            }
            rasterAudio.advance(remaining);
        }
    }
    assert(totalTicks==tick_hz);
    assert(syncTicks==(tick_hz*5*field_hz*field_lines)/1000000);
    assert(samples==44100);
    Deadline audio, timer;
    audio.arm(tick_hz,44100);
    timer.arm(17*4*resolution);
    Tick elapsed=0;
    for(int i=0;i<44100;++i) {
        auto period=audio.remaining();
        elapsed+=period; audio.advance(period);
        assert(audio.due()); audio.reload();
    }
    assert(elapsed==tick_hz);
    assert(timer.remaining()==17*4*resolution);
    timer.advance(timer.remaining()); assert(timer.due());
    timer.reload(); assert(timer.remaining()==17*4*resolution);
    timer.disable(); assert(!timer.active()&&!timer.due());
    Timeline timeline;
    auto second=timeline.quantize(1e9);
    assert(second==tick_hz);
    int n=timeline.budget(second,fast_ticks);
    assert(n==125284075);
    assert(timeline.finish(second,fast_ticks,n,0,false)==second);
    assert(timeline.credit()==0);
    // An instruction overshoots its deadline by 2 cycles; keep time debt
    // when switching from the accelerated profile back to guest slow speed.
    n=timeline.budget(10*fast_ticks,fast_ticks);
    timeline.finish(10*fast_ticks,fast_ticks,n,-2,false);
    assert(timeline.credit()==-2*static_cast<std::int64_t>(fast_ticks));
    assert(timeline.budget(slow_ticks,slow_ticks)==0);
    timeline.finish(slow_ticks,slow_ticks,0,0,false);
    assert(timeline.budget(2*fast_ticks,slow_ticks)==1);
    timeline.reset();
    // Timer/clock register write yields after 3 of 10 requested cycles.
    n=timeline.budget(10*fast_ticks,fast_ticks);
    assert(timeline.finish(10*fast_ticks,fast_ticks,n,7,true)==3*fast_ticks);
    assert(timeline.credit()==0);
    edb::CommandInstallGuard guard;
    for(unsigned i=0;i<sizeof(edb::command_table);++i) {
        auto addr=edb::command_table_start+i;
        assert(guard.observe(addr,edb::command_table[i],59,0xb75d,true)==(addr>=0x7f00));
    }
    assert(!guard.active());
    // Ordinary legacy selection, PREV and negotiation remain visible.
    assert(!guard.observe(0x7f00,102,59,0xb75d,true));
    assert(!guard.observe(0x7f01,126,59,0xb75d,true));
    assert(!guard.observe(0x7f02,0xed,59,0xb75d,true));
    for(unsigned variant=0;variant<4;++variant) {
        for(unsigned i=0;i<53;++i)
            assert(!guard.observe(edb::command_table_start+i,edb::command_table[i],
                59,0xb75d,true));
        if(variant==0) assert(!guard.observe(0x7f00,0x67,59,0xb75d,true));
        if(variant==1) assert(!guard.observe(0x7f00,0x66,60,0xb75d,true));
        if(variant==2) assert(!guard.observe(0x7f00,0x66,59,0x5809,true));
        if(variant==3) { guard.reset(); assert(!guard.observe(0x7f00,0x66,59,0xb75d,true)); }
        assert(!guard.active());
    }
    std::cout<<"PASS exact rate, rational deadlines, integer credit across clock changes, instruction-boundary yield, command installer isolation\n";
}

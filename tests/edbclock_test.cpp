#include "../edbclock.h"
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
    std::cout<<"PASS exact rate, rational deadlines, integer credit across clock changes, instruction-boundary yield\n";
}

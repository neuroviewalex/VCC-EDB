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
    std::cout<<"PASS exact second, raster slices, 44.1 kHz slices, reset, four multiplier cases\n";
}

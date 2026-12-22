// Off-line replay. No display access, running applications, or network.
#include "../macos/menu/follow.hpp"
#include <cassert>
#include <cstdio>
using namespace std::chrono_literals;

int main() {
    const DisplayLayout layout{{1, CGRectMake(0,0,1512,982)}, {2, CGRectMake(-519,-1440,2560,1440)},
                               {3, CGRectMake(-1920,0,1920,1080)}};
    auto pick = [&](double x, double y) { return dominantDisplay(CGRectMake(x,y,800,600), layout); };
    assert(pick(10,20)==1 && pick(-100,-700)==2 && pick(-1800,0)==3);
    assert(pick(-400,0)==0 && pick(-480,0)==3 && pick(-320,0)==1);
    assert(pick(0,-300)==0 && pick(-9999,0)==0);
    assert(!dominantDisplay(CGRectZero,layout));
    DisplayFollow follow;
    follow.configure(1, {}); // default pinned main
    auto see = [&](int ms, unsigned window, unsigned key, unsigned mouse) {
        follow.observe(window, key, mouse, std::chrono::milliseconds(ms));
        return follow.current();
    };
    assert(see(0,2,2,2)==1 && see(400,2,2,2)==1);
    follow.configure(1, {2});
    // Moving pointer and status pill alone must not change displays.
    for (int t=0;t<3000;t+=150) assert(see(t,1,1,2)==1);
    // Pinned pointer on A, foreground on B. No switch until three stable polls.
    assert(see(3000,2,2,1)==1 && see(3150,2,2,1)==1 && see(3300,2,2,1)==2);
    assert(see(3450,1,1,1)==2 && see(3600,0,1,1)==2 && see(3750,1,1,1)==2);
    assert(see(3900,1,1,1)==2 && see(4050,1,1,1)==1);
    assert(see(4200,2,2,2)==1 && see(4350,2,2,2)==1 && see(4500,2,2,2)==2);
    // No new attachment, unapproved display, or slow query may inherit a vote.
    for (int t=4650;t<5600;t+=150) assert(see(t,3,3,3)==2);
    assert(see(5700,1,1,1)==2 && see(5850,1,1,1)==2 && see(6800,1,1,1)==2);
    follow.configure(1, {3}); // revoked current monitor
    assert(follow.current()==1);
    assert(see(7000,3,3,3)==1 && see(7150,3,3,3)==1 && see(7300,3,3,3)==3);
    follow.configure(1,{});
    assert(follow.current()==1);
    follow.configure(1, {2});
    for (int t=7500;t<8100;t+=150) assert(see(t,2,1,1)==1);
    assert(see(8100,2,1,1)==2); // conflicting signals need 600 ms
    follow.configure(1, {});
    assert(follow.current()==1 && !follow.following());
    puts("PASS A-B-A-B, hotplug, debounce, mixed scales, 60% overlap, fixed main, revocation");
}

#include "../src/xseq_engine.hpp"
#include <cassert>
#include <iostream>
using namespace xseq;
int main() {
    Engine e; e.seed(12345);
    assert(e.track(0).steps[0].active);
    assert(!e.track(1).steps[0].active);
    e.setTrackLength(0,64); assert(e.track(0).length==64);
    e.setTuringLength(0,7); assert(e.track(0).turingLength==7);
    e.setTuringLength(0,1); assert(e.track(0).turingLength==1);
    e.setTrackLength(0,16);
    e.generateEuclidean(1,5,16);
    int hits=0; for(int i=0;i<16;i++) hits += e.track(1).steps[i].active;
    assert(hits==5);
    e.setScale(Scale::Major,0);
    assert(e.quantize(61)==60 || e.quantize(61)==62);
    e.settings().scaleLock=false; assert(e.quantize(61)==61);
    e.settings().scaleLock=true;
    auto& t=e.track(2); t.steps[0].active=true; t.steps[0].probability=100;
    t.steps[0].ratchet=4; t.steps[0].gate=50; t.steps[0].note=60;
    auto events=e.triggerStep(2,0,0.0,0.5);
    assert(events.size()==8);
    assert(events[0].status==0x90 && events[1].status==0x80);
    std::array<MidiEvent,16> fixed{};
    auto fixedCount=e.triggerStepInto(2,0,0.0,0.5,fixed.data(),fixed.size());
    assert(fixedCount==8);
    t.turingEnabled=true; t.mutation=0; t.turingProbability=100; e.setFreeze(2,true);
    auto reg=t.turingRegister; auto tm=e.triggerStep(2,0,1.0,0.5);
    assert(t.turingRegister==reg);
    assert(!tm.empty() && tm[0].note>=36 && tm[0].note<=83);
    e.setFreeze(2,false); e.setLock(2,true); reg=t.turingRegister;
    e.triggerStep(2,0,2.0,0.5); assert(t.turingRegister==reg);
    e.setDirection(2,Direction::Reverse);
    // Pattern snapshots and chain order
    auto& p=e.track(3);
    p.steps[4].active=true;
    e.savePattern(3,0);
    p.steps[4].active=false;
    e.savePattern(3,1);
    e.loadPattern(3,0); assert(p.steps[4].active);
    e.loadPattern(3,1); assert(!p.steps[4].active);
    e.setPatternChain({2,0,3,1});
    assert(e.patternForBar(0)==2 && e.patternForBar(3)==1 && e.patternForBar(4)==2);
    std::cout << "MPC X-SEQ OSC engine tests: PASS\n";
}

#include "xseq_engine.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace xseq {
Engine::Engine() {
    for (int i=0;i<kTracks;i++) {
        auto& t=tracks_[i];
        for (auto& step : t.steps) step = Step{};
        t.steps[0].active = (i==0);
        for (auto& bank : t.patternBank) bank = t.steps;
    }
}
void Engine::seed(uint64_t value) {
    for (int i=0;i<kTracks;i++) tracks_[i].rng = value ^ (0x9e3779b97f4a7c15ULL * (i+1));
}
void Engine::setTrackLength(int i, int n) {
    if (i<0 || i>=kTracks || n<1 || n>64) throw std::out_of_range("track length must be 1..64");
    tracks_[i].length = static_cast<uint8_t>(n);
}
void Engine::setTuringLength(int i, int n) {
    if (i<0 || i>=kTracks || n<1 || n>64) throw std::out_of_range("Turing length must be 1..64");
    auto& t=tracks_[i]; t.turingLength=static_cast<uint8_t>(n); t.turingPosition%=t.turingLength;
}
void Engine::setFreeze(int i, bool v) { tracks_.at(i).frozen=v; }
void Engine::savePattern(int i, int slot) {
    if(slot<0 || slot>3) throw std::out_of_range("pattern slot must be A..D (0..3)");
    auto& t=tracks_.at(i); t.patternBank[slot]=t.steps; t.activePattern=static_cast<uint8_t>(slot);
}
void Engine::loadPattern(int i, int slot) {
    if(slot<0 || slot>3) throw std::out_of_range("pattern slot must be A..D (0..3)");
    auto& t=tracks_.at(i); t.steps=t.patternBank[slot]; t.activePattern=static_cast<uint8_t>(slot);
}
void Engine::setPatternChain(const std::vector<uint8_t>& slots) {
    if(slots.empty()) throw std::invalid_argument("pattern chain cannot be empty");
    for(auto slot:slots) if(slot>3) throw std::out_of_range("pattern chain slots must be 0..3");
    patternChain_=slots;
}
int Engine::patternForBar(uint64_t bar) const {
    return patternChain_[static_cast<size_t>(bar % patternChain_.size())];
}
void Engine::setLock(int i, bool v) {
    auto& t=tracks_.at(i);
    if (v && !t.locked) {
        for (int n=0;n<t.turingLength;n++)
            t.lockedNotes[n]=static_cast<uint8_t>((t.turingRegister >> ((n*7)%58)) & 0x7f);
    }
    t.locked=v;
}
void Engine::setDirection(int i, Direction d) { tracks_.at(i).direction=d; }
void Engine::setScale(Scale s, int root) {
    settings_.scale=s; settings_.root=static_cast<uint8_t>((root%12+12)%12);
}
uint32_t Engine::random32(Track& t) {
    uint64_t x=t.rng; x ^= x >> 12; x ^= x << 25; x ^= x >> 27; t.rng=x;
    return static_cast<uint32_t>((x * 2685821657736338717ULL) >> 32);
}
bool Engine::chance(Track& t, int p) { return static_cast<int>(random32(t)%100) < std::clamp(p,0,100); }

void Engine::advanceTuring(Track& t) {
    if (t.frozen || t.locked) return;
    const uint64_t feedback=((t.turingRegister >> 63) ^ (t.turingRegister >> 62) ^
                             (t.turingRegister >> 60) ^ (t.turingRegister >> 59)) & 1ULL;
    t.turingRegister=(t.turingRegister << 1) | feedback;
    if (chance(t, t.mutation)) {
        const int bit=static_cast<int>(random32(t)%64);
        t.turingRegister ^= (1ULL<<bit);
    }
}
int Engine::turingIndex(Track& t) {
    const int len=t.turingLength;
    switch(t.direction) {
    case Direction::Forward: return t.turingPosition++ % len;
    case Direction::Reverse: {
        int p=t.turingPosition++ % len; return len-1-p;
    }
    case Direction::Pendulum: {
        int p=t.turingPosition;
        if (len>1) {
            if (p>=len-1) t.pendulumDirection=-1;
            if (p<=0) t.pendulumDirection=1;
            t.turingPosition=static_cast<uint8_t>(p+t.pendulumDirection);
        } else t.turingPosition=0;
        return p;
    }
    case Direction::Random: return static_cast<int>(random32(t)%len);
    }
    return 0;
}

const std::vector<int>& Engine::intervals(Scale s) {
    static const std::vector<int> chrom{0,1,2,3,4,5,6,7,8,9,10,11};
    static const std::vector<int> major{0,2,4,5,7,9,11}, minor{0,2,3,5,7,8,10};
    static const std::vector<int> dorian{0,2,3,5,7,9,10}, phrygian{0,1,3,5,7,8,10};
    static const std::vector<int> lydian{0,2,4,6,7,9,11}, mixo{0,2,4,5,7,9,10};
    static const std::vector<int> locrian{0,1,3,5,6,8,10}, harmonic{0,2,3,5,7,8,11};
    static const std::vector<int> melodic{0,2,3,5,7,9,11}, pmaj{0,2,4,7,9};
    static const std::vector<int> pmin{0,3,5,7,10}, blues{0,3,5,6,7,10};
    static const std::vector<int> whole{0,2,4,6,8,10}, diminished{0,2,3,5,6,8,9,11};
    switch(s) {
    case Scale::Major:return major; case Scale::Minor:return minor; case Scale::Dorian:return dorian;
    case Scale::Phrygian:return phrygian; case Scale::Lydian:return lydian; case Scale::Mixolydian:return mixo;
    case Scale::Locrian:return locrian; case Scale::HarmonicMinor:return harmonic; case Scale::MelodicMinor:return melodic;
    case Scale::PentatonicMajor:return pmaj; case Scale::PentatonicMinor:return pmin; case Scale::Blues:return blues;
    case Scale::WholeTone:return whole; case Scale::Diminished:return diminished; default:return chrom;
    }
}
int Engine::quantize(int note) const {
    if (!settings_.scaleLock || settings_.scale==Scale::Chromatic) return std::clamp(note+settings_.transpose,0,127);
    const int target=std::clamp(note+settings_.transpose,0,127);
    const auto& iv=intervals(settings_.scale);
    int best=target, bestDist=128;
    for(int candidate=std::max(0,target-12);candidate<=std::min(127,target+12);candidate++) {
        const int pc=(candidate-settings_.root+1200)%12;
        if(std::find(iv.begin(),iv.end(),pc)!=iv.end()) {
            int d=std::abs(candidate-target);
            if(d<bestDist || (d==bestDist && candidate<best)) { best=candidate; bestDist=d; }
        }
    }
    const int strength=std::clamp<int>(settings_.quantizeStrength,0,100);
    return std::clamp(target + static_cast<int>(std::lround((best-target)*strength/100.0)),0,127);
}
void Engine::generateEuclidean(int i, int pulses, int steps, int rotation) {
    if(steps<1 || steps>64 || pulses<0 || pulses>steps) throw std::out_of_range("invalid Euclidean dimensions");
    auto& t=tracks_.at(i); t.length=static_cast<uint8_t>(steps);
    for(int s=0;s<64;s++) t.steps[s].active=false;
    for(int s=0;s<steps;s++) {
        int pos=((s+rotation)%steps+steps)%steps;
        t.steps[s].active = ((pos*pulses)%steps) < pulses;
    }
}
std::vector<MidiEvent> Engine::triggerStep(int i, int stepIndex, double ppq, double dur) {
    std::array<MidiEvent,16> buffer{};
    const size_t count=triggerStepInto(i,stepIndex,ppq,dur,buffer.data(),buffer.size());
    return std::vector<MidiEvent>(buffer.begin(),buffer.begin()+count);
}
size_t Engine::triggerStepInto(int i, int stepIndex, double ppq, double dur,
                               MidiEvent *out, size_t capacity) {
    if(!out || capacity==0) return 0;
    auto& t=tracks_.at(i);
    const int len=std::max<int>(1,t.length);
    const int si=((stepIndex%len)+len)%len;
    if(t.turingEnabled) {
        int ti=turingIndex(t);
        if(!t.frozen && !t.locked) advanceTuring(t);
        const int raw=t.locked ? t.lockedNotes[ti] :
            static_cast<int>((t.turingRegister >> ((ti*7)%58)) & 0x7f);
        t.steps[si].active=chance(t,t.turingProbability);
        const int octaves=std::clamp<int>(settings_.octaveRange,1,8);
        t.steps[si].note=static_cast<uint8_t>(36 + (raw % (octaves*12)));
    }
    Step& s=t.steps[si];
    if(!s.active || !chance(t,s.probability)) return 0;
    const int note=quantize(std::clamp<int>(s.note+t.noteOffset,0,127));
    const int velocity=std::clamp<int>(s.velocity+(s.accent?20:0),1,127);
    const int ratchet=std::clamp<int>(s.ratchet,1,8);
    const double micro=static_cast<double>(s.micro)/96.0;
    const double swing=(si%2 && settings_.swing>50) ? ((settings_.swing-50)/100.0)*(dur*0.5) : 0.0;
    const double sub=dur/ratchet;
    size_t count=0;
    for(int r=0;r<ratchet;r++) {
        const double on=ppq+micro+swing+r*sub;
        const double gate=std::clamp<int>(s.gate,1,100)/100.0;
        if(count<capacity) out[count++]={on,0x90,t.channel,static_cast<uint8_t>(note),
                                         static_cast<uint8_t>(velocity),i,si};
        if(count<capacity) out[count++]={on+sub*gate,0x80,t.channel,static_cast<uint8_t>(note),0,i,si};
    }
    return count;
}
const char* Engine::scaleName(Scale s) {
    static const char* names[]={"Chromatic","Major","Minor","Dorian","Phrygian","Lydian","Mixolydian","Locrian",
      "Harmonic Minor","Melodic Minor","Pentatonic Major","Pentatonic Minor","Blues","Whole Tone","Diminished"};
    return names[static_cast<int>(s)];
}
} // namespace xseq

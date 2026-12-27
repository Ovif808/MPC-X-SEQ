extern "C" {
#include "../third_party/open_mpc_wrapper/engine.h"
}
#include "xseq_engine.hpp"

#include <alsa/asoundlib.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <queue>

namespace {
using Clock = std::chrono::steady_clock;
constexpr uint32_t QSIZE = 8192; // power of two
struct OutEvent {
    int64_t due_ns;
    uint8_t kind;    // 1=note-on, 0=note-off, 2=all-notes-off
    uint8_t channel; // 1..16
    uint8_t note;
    uint8_t velocity;
    uint32_t generation;
};
struct Instance {
    xseq::Engine engine;
    std::array<std::atomic<bool>, xseq::kTracks> muted{};
    std::array<OutEvent, QSIZE> queue{};
    std::atomic<uint32_t> head{0}, tail{0};
    std::atomic<bool> running{true}, playing{false}, runEnabled{true}, panic{false};
    std::atomic<uint32_t> generation{0};
    std::thread sender;
    int selected = 0;
    int selectedStep = 0;
    int chainMode = 0;
    int64_t lastBar = -1;
    std::atomic<bool> fill{false};
    double lastPpq = -1.0;
    int64_t lastStep = -1;
    double lastTempo = 120.0;
    std::atomic<int> portReady{0}; // 0 starting, 1 ready, -1 failed
    std::atomic<uint64_t> dropped{0};
    int changedCursor = -1;
};


template<class T> static void put(std::vector<uint8_t>& b,const T& v) {
    const auto *p=reinterpret_cast<const uint8_t*>(&v); b.insert(b.end(),p,p+sizeof(T));
}
template<class T> static bool take(const std::vector<uint8_t>& b,size_t& at,T& v) {
    if(at+sizeof(T)>b.size()) return false;
    std::memcpy(&v,b.data()+at,sizeof(T)); at+=sizeof(T); return true;
}
static void putStep(std::vector<uint8_t>& b,const xseq::Step& v) {
    uint8_t a=v.active?1:0, ac=v.accent?1:0;
    put(b,a); put(b,v.note); put(b,v.velocity); put(b,v.probability);
    put(b,v.ratchet); put(b,v.gate); put(b,v.micro); put(b,ac);
}
static bool takeStep(const std::vector<uint8_t>& b,size_t& at,xseq::Step& v) {
    uint8_t a=0,ac=0;
    if(!take(b,at,a)||!take(b,at,v.note)||!take(b,at,v.velocity)||
       !take(b,at,v.probability)||!take(b,at,v.ratchet)||!take(b,at,v.gate)||
       !take(b,at,v.micro)||!take(b,at,ac)) return false;
    v.active=a!=0; v.accent=ac!=0; return true;
}
static std::string saveState(Instance *s) {
    std::vector<uint8_t> b; b.reserve(24000);
const uint32_t magic=0x5153584d, version=2; put(b,magic); put(b,version);
    const auto& g=s->engine.settings();
    put(b,g.root); put(b,g.scale); put(b,g.octaveRange); put(b,g.transpose);
    put(b,g.quantizeStrength); put(b,g.swing);
    uint8_t sl=g.scaleLock?1:0; put(b,sl);
    uint8_t run=s->runEnabled.load()?1:0; put(b,run);
    for(int i=0;i<xseq::kTracks;i++) {
        const auto& t=s->engine.track(i);
        put(b,t.length); put(b,t.channel); put(b,t.noteOffset); put(b,t.turingLength);
        put(b,t.mutation); put(b,t.turingProbability); put(b,t.direction);
        uint8_t te=t.turingEnabled?1:0, fr=t.frozen?1:0, lk=t.locked?1:0;
        put(b,te); put(b,fr); put(b,lk); put(b,t.rng); put(b,t.turingRegister);
        put(b,t.turingPosition); put(b,t.pendulumDirection); put(b,t.activePattern);
        b.insert(b.end(),t.lockedNotes.begin(),t.lockedNotes.end());
        for(const auto& st:t.steps) putStep(b,st);
        for(const auto& bank:t.patternBank) for(const auto& st:bank) putStep(b,st);
        uint8_t mu=s->muted[i].load()?1:0; put(b,mu);
    }
    static const char hex[]="0123456789ABCDEF";
    std::string out; out.reserve(b.size()*2);
    for(uint8_t v:b) { out.push_back(hex[v>>4]); out.push_back(hex[v&15]); }
    return out;
}
static bool loadState(Instance *s,const char *hex) {
    if(!hex) return false;
    size_t n=std::strlen(hex); if((n&1)||n>60000) return false;
    std::vector<uint8_t> b; b.reserve(n/2);
    auto nib=[](char c)->int {
        if(c>='0'&&c<='9') return c-'0';
        if(c>='A'&&c<='F') return c-'A'+10;
        if(c>='a'&&c<='f') return c-'a'+10;
        return -1;
    };
    for(size_t i=0;i<n;i+=2) { int a=nib(hex[i]),d=nib(hex[i+1]); if(a<0||d<0)return false; b.push_back((a<<4)|d); }
    size_t at=0; uint32_t magic=0,version=0;
    if(!take(b,at,magic)||!take(b,at,version)||magic!=0x5153584d||(version!=1&&version!=2))return false;
    auto& g=s->engine.settings(); uint8_t sl=0, run=1;
    if(!take(b,at,g.root)||!take(b,at,g.scale)||!take(b,at,g.octaveRange)||!take(b,at,g.transpose)||
       !take(b,at,g.quantizeStrength)||!take(b,at,g.swing)||!take(b,at,sl)) return false;
    if(version>=2 && !take(b,at,run)) return false;
g.scaleLock=sl!=0;
s->runEnabled.store(run!=0);
    for(int i=0;i<xseq::kTracks;i++) {
        auto& t=s->engine.track(i); uint8_t te=0,fr=0,lk=0,mu=0;
        if(!take(b,at,t.length)||!take(b,at,t.channel)||!take(b,at,t.noteOffset)||!take(b,at,t.turingLength)||
           !take(b,at,t.mutation)||!take(b,at,t.turingProbability)||!take(b,at,t.direction)||
           !take(b,at,te)||!take(b,at,fr)||!take(b,at,lk)||!take(b,at,t.rng)||
           !take(b,at,t.turingRegister)||!take(b,at,t.turingPosition)||!take(b,at,t.pendulumDirection)||
           !take(b,at,t.activePattern)) return false;
        t.turingEnabled=te!=0; t.frozen=fr!=0; t.locked=lk!=0;
        if(at+t.lockedNotes.size()>b.size()) return false;
        std::copy_n(b.begin()+at,t.lockedNotes.size(),t.lockedNotes.begin()); at+=t.lockedNotes.size();
        for(auto& st:t.steps) if(!takeStep(b,at,st)) return false;
        for(auto& bank:t.patternBank) for(auto& st:bank) if(!takeStep(b,at,st)) return false;
        if(!take(b,at,mu)) return false;
        s->muted[i].store(mu!=0);
    }
    return at==b.size();
}

static int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        Clock::now().time_since_epoch()).count();
}
static bool push(Instance *s, const OutEvent& e) {
    uint32_t h=s->head.load(std::memory_order_relaxed);
    uint32_t t=s->tail.load(std::memory_order_acquire);
    if (h-t >= QSIZE) { s->dropped++; return false; }
    s->queue[h & (QSIZE-1)] = e;
    s->head.store(h+1,std::memory_order_release);
    return true;
}
static bool pop(Instance *s, OutEvent& e) {
    uint32_t t=s->tail.load(std::memory_order_relaxed);
    uint32_t h=s->head.load(std::memory_order_acquire);
    if(t==h) return false;
    e=s->queue[t & (QSIZE-1)];
    s->tail.store(t+1,std::memory_order_release);
    return true;
}
static void sendAllNotesOff(snd_seq_t *seq, int port) {
    for(int ch=0;ch<16;ch++) {
        snd_seq_event_t ev; snd_seq_ev_clear(&ev);
        snd_seq_ev_set_source(&ev,port); snd_seq_ev_set_subs(&ev); snd_seq_ev_set_direct(&ev);
        snd_seq_ev_set_controller(&ev,ch,123,0);
        snd_seq_event_output_direct(seq,&ev);
    }
}
static void senderMain(Instance *s) {
    snd_seq_t *seq=nullptr;
    int port=-1;
    if(snd_seq_open(&seq,"default",SND_SEQ_OPEN_OUTPUT,0)<0) {
        s->portReady.store(-1); return;
    }
    snd_seq_set_client_name(seq,"OSC MPC X-SEQ");
    port=snd_seq_create_simple_port(seq,"X-SEQ MIDI",
        SND_SEQ_PORT_CAP_READ|SND_SEQ_PORT_CAP_SUBS_READ,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC|SND_SEQ_PORT_TYPE_APPLICATION);
    if(port<0) { snd_seq_close(seq); s->portReady.store(-1); return; }
    s->portReady.store(1);
    struct Later { bool operator()(const OutEvent& a,const OutEvent& b) const { return a.due_ns>b.due_ns; } };
    std::priority_queue<OutEvent,std::vector<OutEvent>,Later> pending;
    OutEvent e{};
    while(s->running.load() || s->tail.load()!=s->head.load()) {
        if(s->panic.exchange(false)) sendAllNotesOff(seq,port);
        while(pop(s,e)) pending.push(e);
        if(pending.empty()) {
            std::this_thread::sleep_for(std::chrono::microseconds(200));
            continue;
        }
        const int64_t wait=pending.top().due_ns-nowNs();
        if(wait>0) {
            // Recheck the SPSC queue frequently: a tempo/position correction may add an earlier event.
            std::this_thread::sleep_for(std::chrono::nanoseconds(std::min<int64_t>(wait,100000)));
            continue;
        }
        e=pending.top(); pending.pop();
        snd_seq_event_t ev; snd_seq_ev_clear(&ev);
        snd_seq_ev_set_source(&ev,port); snd_seq_ev_set_subs(&ev); snd_seq_ev_set_direct(&ev);
        if(e.generation!=s->generation.load(std::memory_order_acquire)) continue;
        if(e.kind==2) snd_seq_ev_set_controller(&ev,e.channel-1,123,0);
        else if(e.kind==1) snd_seq_ev_set_noteon(&ev,e.channel-1,e.note,e.velocity);
        else snd_seq_ev_set_noteoff(&ev,e.channel-1,e.note,0);
        snd_seq_event_output_direct(seq,&ev);
    }
    sendAllNotesOff(seq,port);
    snd_seq_close(seq);
    s->portReady.store(0);
}
static int asInt(const char *v, int fallback=0) {
    if(!v || !*v) return fallback;
    char *end=nullptr; long n=strtol(v,&end,10);
    return (end && *end==0) ? static_cast<int>(n) : fallback;
}
static bool asBool(const char *v) { return asInt(v)!=0 || (v && (!strcmp(v,"true") || !strcmp(v,"on"))); }
static const char* directionName(xseq::Direction d) {
    switch(d) { case xseq::Direction::Reverse:return "Reverse"; case xseq::Direction::Pendulum:return "Pendulum";
    case xseq::Direction::Random:return "Random"; default:return "Forward"; }
}
static xseq::Direction parseDirection(const char *v) {
    if(!strcmp(v,"Reverse")) return xseq::Direction::Reverse;
    if(!strcmp(v,"Pendulum")) return xseq::Direction::Pendulum;
    if(!strcmp(v,"Random")) return xseq::Direction::Random;
    return xseq::Direction::Forward;
}
static xseq::Scale parseScale(const char *v) {
    static const char *names[]={"Chromatic","Major","Minor","Dorian","Phrygian","Lydian","Mixolydian",
      "Locrian","Harmonic Minor","Melodic Minor","Pentatonic Major","Pentatonic Minor","Blues","Whole Tone","Diminished"};
    for(int i=0;i<15;i++) if(!strcmp(v,names[i])) return static_cast<xseq::Scale>(i);
    return xseq::Scale::Chromatic;
}
static int scaleIndex(xseq::Scale s) { return static_cast<int>(s); }
static int parseRoot(const char *v) {
    static const char *names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    for(int i=0;i<12;i++) if(!strcmp(v,names[i])) return i;
    return std::clamp(asInt(v),0,11);
}
static const char *rootName(int root) {
    static const char *names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return names[(root%12+12)%12];
}
static void enqueueMidi(Instance *s, const xseq::MidiEvent& m, int64_t baseNs, double ppq, double bpm) {
    const double seconds=(m.ppq-ppq)*60.0/bpm;
    OutEvent e{};
    e.due_ns=baseNs+static_cast<int64_t>(std::max(0.0,seconds)*1e9);
    e.kind=(m.status&0xf0)==0x90 && m.velocity ? 1 : 0;
    e.channel=m.channel; e.note=m.note; e.velocity=m.velocity; e.generation=s->generation.load(std::memory_order_relaxed);
    push(s,e);
}
static void *create(const char*) {
    auto *s=new Instance();
    for(auto& m:s->muted) m.store(false);
    s->engine.seed(0x4f53435f58534551ULL);
    s->sender=std::thread(senderMain,s);
    return s;
}
static void destroy(void *p) {
    auto *s=static_cast<Instance*>(p);
    if(!s) return;
    s->running.store(false);
    if(s->sender.joinable()) s->sender.join();
    delete s;
}
static void midi(void*, const uint8_t*, int) {}
static void setParam(void *p,const char *key,const char *val) {
    auto *s=static_cast<Instance*>(p); if(!s||!key||!val) return;
    if(!strcmp(key,"state")) { loadState(s,val); s->changedCursor=0; return; }
    auto& t=s->engine.track(s->selected);
    if(!strcmp(key,"track_select")) {
        int next=std::clamp(asInt(val),0,7);
        if(next!=s->selected) { s->selected=next; s->changedCursor=0; }
        return;
    }
    if(!strcmp(key,"step_select")) {
        int next=std::clamp(asInt(val,1),1,64)-1;
        if(next!=s->selectedStep) { s->selectedStep=next; s->changedCursor=0; }
        return;
    }
    if(!strcmp(key,"note")) { t.steps[s->selectedStep].note=(uint8_t)std::clamp(asInt(val,60),0,127); return; }
    if(!strcmp(key,"velocity")) { t.steps[s->selectedStep].velocity=(uint8_t)std::clamp(asInt(val,100),1,127); return; }
    if(!strcmp(key,"probability")) { t.steps[s->selectedStep].probability=(uint8_t)std::clamp(asInt(val,100),0,100); return; }
    if(!strcmp(key,"ratchet")) { t.steps[s->selectedStep].ratchet=(uint8_t)std::clamp(asInt(val,1),1,8); return; }
    if(!strcmp(key,"gate")) { t.steps[s->selectedStep].gate=(uint8_t)std::clamp(asInt(val,80),1,100); return; }
    if(!strcmp(key,"micro")) { t.steps[s->selectedStep].micro=(int8_t)std::clamp(asInt(val),-24,24); return; }
    if(!strcmp(key,"accent")) { t.steps[s->selectedStep].accent=asBool(val); return; }
    if(!strcmp(key,"track_length")) { s->engine.setTrackLength(s->selected,std::clamp(asInt(val,16),1,64)); return; }
    if(!strcmp(key,"track_channel")) { t.channel=static_cast<uint8_t>(std::clamp(asInt(val,1),1,16)); return; }
    if(!strcmp(key,"track_mute")) { s->muted[s->selected].store(asBool(val)); s->generation.fetch_add(1); s->panic.store(true); return; }
    if(!strcmp(key,"turing_enable")) { t.turingEnabled=asBool(val); return; }
    if(!strcmp(key,"turing_length")) { s->engine.setTuringLength(s->selected,std::clamp(asInt(val,16),1,64)); return; }
    if(!strcmp(key,"mutation")) { t.mutation=static_cast<uint8_t>(std::clamp(asInt(val),0,100)); return; }
    if(!strcmp(key,"turing_probability")) { t.turingProbability=static_cast<uint8_t>(std::clamp(asInt(val,50),0,100)); return; }
    if(!strcmp(key,"freeze")) { s->engine.setFreeze(s->selected,asBool(val)); return; }
    if(!strcmp(key,"lock")) { s->engine.setLock(s->selected,asBool(val)); return; }
    if(!strcmp(key,"direction")) { s->engine.setDirection(s->selected,parseDirection(val)); return; }
    if(!strcmp(key,"root")) { s->engine.setScale(s->engine.settings().scale,parseRoot(val)); return; }
    if(!strcmp(key,"octave_range")) { s->engine.settings().octaveRange=(uint8_t)std::clamp(asInt(val,4),1,8); return; }
    if(!strcmp(key,"fill")) { s->fill.store(asBool(val)); return; }
    if(!strcmp(key,"pattern_chain")) {
        if(!strcmp(val,"A-B")) { s->chainMode=1; s->engine.setPatternChain({0,1}); }
        else if(!strcmp(val,"A-B-C-D")) { s->chainMode=2; s->engine.setPatternChain({0,1,2,3}); }
        else if(!strcmp(val,"A-C")) { s->chainMode=3; s->engine.setPatternChain({0,2}); }
        else if(!strcmp(val,"D-C-B-A")) { s->chainMode=4; s->engine.setPatternChain({3,2,1,0}); }
        else { s->chainMode=0; s->engine.setPatternChain({0}); }
        s->lastBar=-1; return;
    }
    if(!strcmp(key,"scale")) { s->engine.setScale(parseScale(val),s->engine.settings().root); return; }
    if(!strcmp(key,"scale_lock")) { s->engine.settings().scaleLock=asBool(val); return; }
    if(!strcmp(key,"quantize")) { s->engine.settings().quantizeStrength=static_cast<uint8_t>(std::clamp(asInt(val,100),0,100)); return; }
    if(!strcmp(key,"transpose")) { s->engine.settings().transpose=static_cast<int8_t>(std::clamp(asInt(val),-24,24)); return; }
    if(!strcmp(key,"swing")) { s->engine.settings().swing=static_cast<uint8_t>(std::clamp(asInt(val,50),50,75)); return; }
    if(!strcmp(key,"run")) { if(!asBool(val)) { s->generation.fetch_add(1); s->panic.store(true); } s->runEnabled.store(asBool(val)); return; }
        if(!strncmp(key,"step_",5)) {
        int n=asInt(key+5)-1;
        if(n>=0 && n<64) {
            s->selectedStep=n;
            t.steps[n].active=asBool(val);
            s->changedCursor=0;
        }
        return;
    }
    if(!strcmp(key,"euclid_pulses")) { s->engine.generateEuclidean(s->selected,std::clamp(asInt(val),0,(int)t.length),t.length); return; }
    if(!strcmp(key,"save_A")) { s->engine.savePattern(s->selected,0); return; }
    if(!strcmp(key,"save_B")) { s->engine.savePattern(s->selected,1); return; }
    if(!strcmp(key,"save_C")) { s->engine.savePattern(s->selected,2); return; }
    if(!strcmp(key,"save_D")) { s->engine.savePattern(s->selected,3); return; }
    if(!strcmp(key,"load_A")) { s->engine.loadPattern(s->selected,0); return; }
    if(!strcmp(key,"load_B")) { s->engine.loadPattern(s->selected,1); return; }
    if(!strcmp(key,"load_C")) { s->engine.loadPattern(s->selected,2); return; }
    if(!strcmp(key,"load_D")) { s->engine.loadPattern(s->selected,3); return; }
}
static int getParam(void *p,const char *key,char *buf,int n) {
    auto *s=static_cast<Instance*>(p); if(!s||!key||!buf||n<2) return 0;
    if(!strcmp(key,"state")) {
        std::string state=saveState(s);
        if((int)state.size()+1>n) return 0;
        std::memcpy(buf,state.c_str(),state.size()+1); return (int)state.size();
    }
    auto& t=s->engine.track(s->selected);
    if(!strcmp(key,"track_select")) return snprintf(buf,n,"%d",s->selected);
    if(!strcmp(key,"step_select")) return snprintf(buf,n,"%d",s->selectedStep+1);
    if(!strcmp(key,"note")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].note);
    if(!strcmp(key,"velocity")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].velocity);
    if(!strcmp(key,"probability")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].probability);
    if(!strcmp(key,"ratchet")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].ratchet);
    if(!strcmp(key,"gate")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].gate);
    if(!strcmp(key,"micro")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].micro);
    if(!strcmp(key,"accent")) return snprintf(buf,n,"%d",t.steps[s->selectedStep].accent?1:0);
    if(!strcmp(key,"track_length")) return snprintf(buf,n,"%d",t.length);
    if(!strcmp(key,"track_channel")) return snprintf(buf,n,"%d",t.channel);
    if(!strcmp(key,"track_mute")) return snprintf(buf,n,"%d",s->muted[s->selected].load()?1:0);
    if(!strcmp(key,"turing_enable")) return snprintf(buf,n,"%d",t.turingEnabled?1:0);
    if(!strcmp(key,"turing_length")) return snprintf(buf,n,"%d",t.turingLength);
    if(!strcmp(key,"mutation")) return snprintf(buf,n,"%d",t.mutation);
    if(!strcmp(key,"turing_probability")) return snprintf(buf,n,"%d",t.turingProbability);
    if(!strcmp(key,"freeze")) return snprintf(buf,n,"%d",t.frozen?1:0);
    if(!strcmp(key,"lock")) return snprintf(buf,n,"%d",t.locked?1:0);
    if(!strcmp(key,"direction")) return snprintf(buf,n,"%s",directionName(t.direction));
    if(!strcmp(key,"root")) return snprintf(buf,n,"%s",rootName(s->engine.settings().root));
    if(!strcmp(key,"octave_range")) return snprintf(buf,n,"%d",s->engine.settings().octaveRange);
    if(!strcmp(key,"fill")) return snprintf(buf,n,"%d",s->fill.load()?1:0);
    if(!strcmp(key,"pattern_chain")) {
        static const char *m[]={"Off","A-B","A-B-C-D","A-C","D-C-B-A"};
        return snprintf(buf,n,"%s",m[std::clamp(s->chainMode,0,4)]);
    }
    if(!strcmp(key,"scale")) return snprintf(buf,n,"%s",xseq::Engine::scaleName(s->engine.settings().scale));
    if(!strcmp(key,"scale_lock")) return snprintf(buf,n,"%d",s->engine.settings().scaleLock?1:0);
    if(!strcmp(key,"quantize")) return snprintf(buf,n,"%d",s->engine.settings().quantizeStrength);
    if(!strcmp(key,"transpose")) return snprintf(buf,n,"%d",(int)s->engine.settings().transpose);
    if(!strcmp(key,"swing")) return snprintf(buf,n,"%d",s->engine.settings().swing);
    if(!strcmp(key,"run")) return snprintf(buf,n,"%d",s->runEnabled.load()?1:0);
    if(!strcmp(key,"midi_status")) return snprintf(buf,n,"%s",s->portReady.load()==1?"ALSA READY":s->portReady.load()==-1?"ALSA ERROR":"STARTING");
    if(!strcmp(key,"dropped_events")) return snprintf(buf,n,"%llu",(unsigned long long)s->dropped.load());
    if(!strncmp(key,"step_",5)) {
        int k=asInt(key+5)-1; if(k>=0&&k<64) return snprintf(buf,n,"%d",t.steps[k].active?1:0);
    }
    return 0;
}
static void render(void*,int16_t *out,int frames) {
    if(out) std::memset(out,0,(size_t)frames*2*sizeof(int16_t));
}
static void songPos(void *p,double ppq,double bpm,int playing,int frames) {
    auto *s=static_cast<Instance*>(p); if(!s) return;
    if(!playing || !s->runEnabled.load() || ppq<0 || bpm<=0 || frames<=0) {
        if(s->playing.exchange(false)) { s->generation.fetch_add(1); s->panic.store(true); }
        s->lastPpq=-1; s->lastStep=-1; return;
    }
    s->playing.store(true);
    const int64_t bar=(int64_t)std::floor(ppq/4.0);
    if(s->chainMode!=0 && bar!=s->lastBar) {
        const int slot=s->engine.patternForBar((uint64_t)std::max<int64_t>(0,bar));
        for(int tr=0;tr<xseq::kTracks;tr++) s->engine.loadPattern(tr,slot);
        s->lastBar=bar;
    }
    const double blockPpq=(double)frames*bpm/(60.0*44100.0);
    const double end=ppq+blockPpq;
    int64_t first=(int64_t)std::ceil(ppq*4.0-1e-8);
    int64_t last=(int64_t)std::ceil(end*4.0-1e-8);
    // Re-anchor on a locate, loop wrap, or a substantial host position discontinuity.
    if(s->lastPpq>=0 && std::fabs(ppq-s->lastPpq)>1.0) {
        s->generation.fetch_add(1); s->panic.store(true); s->lastStep=first-1;
    }
    if(s->lastStep<first-1) s->lastStep=first-1;
    const int64_t base=nowNs();
    std::array<xseq::MidiEvent,1024> events{};
    size_t count=0;
    for(int64_t k=std::max(first,s->lastStep+1);k<last;k++) {
        const double stepPpq=(double)k/4.0;
        for(int tr=0;tr<xseq::kTracks;tr++) {
            if(s->muted[tr].load()) continue;
            auto& track=s->engine.track(tr);
            const int stepIndex=(int)(k % std::max<int>(1,track.length));
            const bool forceFill=s->fill.load() && !track.turingEnabled;
            const bool savedActive=track.steps[stepIndex].active;
            if(forceFill) track.steps[stepIndex].active=true;
            std::array<xseq::MidiEvent,16> generated{};
            const size_t generatedCount=s->engine.triggerStepInto(
                tr,stepIndex,stepPpq,0.25,generated.data(),generated.size());
            if(forceFill) track.steps[stepIndex].active=savedActive;
            for(size_t gi=0;gi<generatedCount;gi++) {
                if(count<events.size()) events[count++]=generated[gi];
            }
        }
        s->lastStep=k;
    }
    std::sort(events.begin(),events.begin()+count,[](const auto&a,const auto&b){
        if(a.ppq!=b.ppq) return a.ppq<b.ppq;
        return a.status==0x80 && b.status==0x90;
    });
    for(size_t i=0;i<count;i++) enqueueMidi(s,events[i],base,ppq,bpm);
    s->lastPpq=ppq; s->lastTempo=bpm;
}
static const mpc_engine_t ENGINE={create,destroy,midi,setParam,getParam,render,nullptr,songPos};
}
extern "C" const mpc_engine_t *mpc_engine(void) { return &ENGINE; }
extern "C" int mpc_engine_changed(void *p,char *key,int len) {
    auto *s=static_cast<Instance*>(p);
    if(!s||!key||len<2||s->changedCursor<0) return 0;
    static const char *fixed[]={"track_length","track_channel","track_mute","turing_enable",
      "turing_length","mutation","turing_probability","freeze","lock","direction",
      "step_select","note","velocity","probability","ratchet","gate","micro","accent"};
    const int fixedN=(int)(sizeof(fixed)/sizeof(fixed[0]));
    int c=s->changedCursor++;
    if(c<fixedN) { std::snprintf(key,len,"%s",fixed[c]); return 1; }
    c-=fixedN;
    if(c<64) { std::snprintf(key,len,"step_%d",c+1); return 1; }
    s->changedCursor=-1; return 0;
}

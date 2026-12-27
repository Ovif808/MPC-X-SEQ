#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <string>

namespace xseq {
constexpr int kTracks = 8;
constexpr int kMaxSteps = 64;

enum class Direction : uint8_t { Forward, Reverse, Pendulum, Random };
enum class Scale : uint8_t {
    Chromatic, Major, Minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian,
    HarmonicMinor, MelodicMinor, PentatonicMajor, PentatonicMinor, Blues,
    WholeTone, Diminished
};

struct Step {
    bool active = false;
    uint8_t note = 60;
    uint8_t velocity = 100;
    uint8_t probability = 100;
    uint8_t ratchet = 1;
    uint8_t gate = 80;       // percentage of step duration
    int8_t micro = 0;        // signed ticks, 1 tick = 1/96 quarter note
    bool accent = false;
};

struct Track {
    std::array<Step, kMaxSteps> steps{};
    std::array<std::array<Step, kMaxSteps>, 4> patternBank{}; // A/B/C/D snapshots
    uint8_t activePattern = 0;
    uint8_t length = 16;
    uint8_t channel = 1;     // MIDI 1..16
    uint8_t noteOffset = 0;
    uint8_t turingLength = 16;
    uint8_t mutation = 12;   // percent
    uint8_t turingProbability = 50;
    Direction direction = Direction::Forward;
    bool turingEnabled = false;
    bool frozen = false;
    bool locked = false;
    uint64_t rng = 0x9e3779b97f4a7c15ULL;
    uint64_t turingRegister = 0xA5C39E71D4B2680FULL;
    uint8_t turingPosition = 0;
    int8_t pendulumDirection = 1;
    std::array<uint8_t, kMaxSteps> lockedNotes{}; // stored 7-bit Turing pitch values
};

struct Settings {
    uint8_t root = 0; // C
    Scale scale = Scale::Chromatic;
    uint8_t octaveRange = 4;
    int8_t transpose = 0;
    uint8_t quantizeStrength = 100;
    uint8_t swing = 50; // 50..75
    bool scaleLock = true;
};

struct MidiEvent {
    double ppq = 0.0;
    uint8_t status = 0x90;
    uint8_t channel = 1;
    uint8_t note = 60;
    uint8_t velocity = 100;
    int track = 0;
    int step = 0;
};

class Engine {
public:
    Engine();
    Track& track(int i) { return tracks_.at(i); }
    const Track& track(int i) const { return tracks_.at(i); }
    Settings& settings() { return settings_; }
    const Settings& settings() const { return settings_; }

    void setTrackLength(int track, int length);
    void setTuringLength(int track, int length);
    void setFreeze(int track, bool frozen);
    void setLock(int track, bool locked);
    void setDirection(int track, Direction direction);
    void setScale(Scale scale, int root);
    void generateEuclidean(int track, int pulses, int steps, int rotation = 0);
    void savePattern(int track, int slot);
    void loadPattern(int track, int slot);
    void setPatternChain(const std::vector<uint8_t>& slots);
    int patternForBar(uint64_t bar) const;
    void seed(uint64_t seed);

    // Advance one musical step on a track. Returns note-ons at absolute PPQ.
    std::vector<MidiEvent> triggerStep(int track, int stepIndex, double stepPpq,
                                       double stepDurationPpq);
    size_t triggerStepInto(int track, int stepIndex, double stepPpq, double stepDurationPpq,
                           MidiEvent *out, size_t capacity);
    int quantize(int midiNote) const;
    static const char* scaleName(Scale scale);

private:
    std::array<Track, kTracks> tracks_{};
    Settings settings_{};
    std::vector<uint8_t> patternChain_{0,1,2,3};
    uint32_t random32(Track& t);
    bool chance(Track& t, int percent);
    void advanceTuring(Track& t);
    int turingIndex(Track& t);
    static const std::vector<int>& intervals(Scale scale);
};
} // namespace xseq

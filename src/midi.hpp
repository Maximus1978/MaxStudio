#pragma once
#include "audio.hpp"
#include <array>
#include <memory>

namespace studio {
enum class Instrument : unsigned {Audio, Drums, Bass, Keys};
struct Note {
    unsigned start=0, length=1, pitch=60, velocity=96, channel=0;
    // A punch may retain a slice of a sounding note. Continue its original oscillator and envelope.
    unsigned voiceOffset=0,originalLength=0;
    unsigned end() const {return start+length;}
};
struct HeldNote {Note note; bool released=false;};
// Used by WinMM input, mouse performance and Standard MIDI File decoding.
class MidiPass {
    std::vector<HeldNote> held;
    std::array<bool,16> pedal{};
    void close(size_t index,unsigned time);
public:
    std::vector<Note> notes;
    void message(unsigned status,unsigned key,unsigned value,unsigned frame);
    void finish(unsigned frame);
    unsigned velocity(unsigned pitch) const;
    size_t active() const {return held.size();}
};
std::vector<Note> readMidi(const Path& path,unsigned projectBpm=0);
void writeMidi(const Path& path,const std::vector<Note>& notes);
int midiSample(Instrument kind,unsigned preset,unsigned pitch,unsigned velocity,unsigned age);
unsigned voiceDuration(Instrument kind,unsigned pitch,unsigned heldFrames);
class MidiLayer : public AudioLayer {
    struct Voice {unsigned serial=0, age=0;};
    std::array<std::atomic<unsigned>,128> gates{};
    std::array<Voice,128> voices{};
    std::shared_ptr<const std::vector<int16_t>> loop;
    size_t loopCursor=0;
    Instrument kind=Instrument::Keys;
    unsigned preset=0;
public:
    void prepare(Instrument instrument,unsigned sound);
    void gate(unsigned pitch,unsigned velocity,bool retrigger);
    void silence();
    void pattern(std::vector<int16_t> pcm);
    void render(int16_t* output,unsigned frames) override;
};
}

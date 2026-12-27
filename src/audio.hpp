#pragma once
#include <algorithm>
#include <windows.h>
#include <miniaudio.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace studio {
using Path = std::filesystem::path;
constexpr unsigned rate = 44100, channels = 2, maxFrames = 30 * 60 * rate;

// Musical positions are rounded once at the destination, never accumulated beat by beat.
struct MusicalTime {
    unsigned bpm=120, numerator=4, denominator=4;
    static constexpr unsigned pulse=rate*60;
    bool valid() const {return bpm>=40 && bpm<=240 && (numerator==3 || numerator==4) && denominator==4;}
    constexpr unsigned steps() const {return numerator*16/denominator;}
    constexpr unsigned beat(unsigned i=1) const {
        return unsigned((uint64_t(i)*pulse*4+bpm*denominator/2)/(bpm*denominator));
    }
    constexpr unsigned bar(unsigned i=1) const {return beat(i*numerator);}
    unsigned step(unsigned i) const {return unsigned((uint64_t(i)*pulse+bpm*2)/(bpm*4));}
    unsigned beatAt(unsigned frame) const {
        return unsigned(((2ull*frame+1)*bpm*denominator-1)/(8ull*pulse));
    }
    unsigned nearestBeat(unsigned frame) const {
        auto i=beatAt(frame);
        return frame-beat(i)<beat(i+1)-frame?beat(i):beat(i+1);
    }
    unsigned tick(unsigned frame) const {
        auto i=beatAt(frame);
        return unsigned(uint64_t(frame-beat(i))*960/(beat(i+1)-beat(i)));
    }
    unsigned countMs() const {return unsigned((uint64_t(bar())*1000+rate/2)/rate);}
};

struct Endpoint {
    ma_device_id id;
    std::wstring name;
    bool preferred;
    std::wstring key() const { return std::wstring(std::begin(id.wasapi), std::find(std::begin(id.wasapi), std::end(id.wasapi), 0)); }
};

std::wstring wide(const char* utf8);
void check(ma_result result, const char* operation);

struct AudioLayer {
    virtual void render(int16_t* output,unsigned frames)=0;
    virtual ~AudioLayer()=default;
};
class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    void devices(std::vector<Endpoint>& inputs, std::vector<Endpoint>& outputs);
    void monitor(const Endpoint& input, bool loopback = false);
    void disarm();
    void enableClick(bool on){clickEnabled.store(on);}
    // Set before starting the output. The callback alone advances the beat clock.
    void beginBeatAt(unsigned frame,MusicalTime time={}){
        clock=time;clickFrame=frame;clickBeat=clock.beatAt(frame);
    }
    void record(const Path& file); // Explicitly starts a fresh take on the prepared input.
    // Render is paced by the selected output; capture starts at the first render block.
    // Start the output before the musical count so the Windows stream fade-in
    // ends in silence. Drop exactly the same number of input frames.
    static constexpr unsigned primeMs=40, primeFrames=rate*primeMs/1000;
    static constexpr unsigned leadFrames = MusicalTime{}.bar();
    void overdub(const Path& file, const Endpoint& input, const Endpoint& output, std::vector<int16_t> backing);
    void preparePerformance(std::vector<int16_t> backing);
    void render(void* buffer, unsigned frames);
    void play(std::vector<int16_t> pcm, const Endpoint& output,AudioLayer* layer=nullptr,bool countIn=false);
    Path stopRecording();
    void play(const Path& file, const Endpoint& output);
    void stopPlaying();
    bool armed() const { return inputOpen; }
    bool recording() const { return writer.joinable(); }
    bool playing() const { return outputOpen && !backingActive; }
    bool captureLost() const;
    void signalCaptureLoss() { interrupted=true; }
    bool playbackEnded() const;
    bool outputLost() const { return outputOpen && ma_device_get_state(&outputDevice) != ma_device_state_started; }
    bool needsStop() const { return failed || limit; }
    int readMasterPeak(){return masterPeak.exchange(0);}
    int readPeak() { return peak.exchange(0); }
    std::wstring format(bool output) const;

    // The synthetic test supplies the same interleaved PCM blocks as the device callback.
    void beginFile(const Path& file);
    void ingest(const int16_t* samples, unsigned frames);
    static std::vector<int16_t> readTake(const Path& file);

private:
    static void onCapture(ma_device*, void*, const void*, ma_uint32);
    static void onPlayback(ma_device*, void*, const void*, ma_uint32);
    void drain();
    void finishWriter();
    ma_context context{};
    bool contextReady = false;
    ma_device inputDevice{}, outputDevice{};
    bool inputOpen = false, outputOpen = false;
    ma_pcm_rb queue{};
    std::atomic<int> peak{0},masterPeak{0};
    std::atomic<bool> writing{false}, failed{false}, limit{false}, played{false};
    unsigned submitted = 0;
    std::thread writer;
    FILE* stream = nullptr;
    Path destination, partial;
    std::vector<int16_t> playback;
    AudioLayer* layer=nullptr;
    size_t cursor = 0;
    bool backingActive=false;
    std::atomic<bool> captureGate{true};
    MusicalTime clock;
    unsigned primeOut=0,primeIn=0;
    unsigned leadRemaining=0,clickFrame=0,clickBeat=0;
    std::atomic<bool> clickEnabled{false};
    std::atomic<bool> interrupted{false};
    std::atomic<ULONGLONG> heartbeat{0};
};
}

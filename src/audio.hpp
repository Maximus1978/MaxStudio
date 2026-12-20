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
    void beginBeatAt(unsigned frame){clickPhase=frame%(rate/2);}
    void record(const Path& file); // Explicitly starts a fresh take on the prepared input.
    // Render is paced by the selected output; capture starts at the first render block.
    static constexpr unsigned leadFrames = rate * 3 / 2;
    void overdub(const Path& file, const Endpoint& input, const Endpoint& output, std::vector<int16_t> backing);
    void preparePerformance(std::vector<int16_t> backing);
    void render(void* buffer, unsigned frames);
    void play(std::vector<int16_t> pcm, const Endpoint& output,AudioLayer* layer=nullptr);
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
    unsigned leadRemaining = 0,clickPhase=0;
    std::atomic<bool> clickEnabled{false};
    std::atomic<bool> interrupted{false};
    std::atomic<ULONGLONG> heartbeat{0};
};
}

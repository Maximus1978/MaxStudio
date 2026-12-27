#include <algorithm>
#include "audio.hpp"
#include <array>
#include <chrono>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace studio {
std::wstring wide(const char* s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring result(n, 0);
    if (n) { MultiByteToWideChar(CP_UTF8, 0, s, -1, result.data(), n); result.pop_back(); }
    return result;
}

void check(ma_result r, const char* op) {
    if (r != MA_SUCCESS) throw std::runtime_error(std::string(op) + " (" + std::to_string(r) + "): " + ma_result_description(r));
}

Session::Session() {
    check(ma_pcm_rb_init(ma_format_s16, channels, 2 * rate, nullptr, nullptr, &queue), "PCM buffer");
}
Session::~Session() {
    disarm();
    if (writer.joinable()) {
        try { finishWriter(); } catch (...) {} // Explicit Stop reports errors to the user.
    }
    stopPlaying();
    if (contextReady) ma_context_uninit(&context);
    ma_pcm_rb_uninit(&queue);
}

void Session::devices(std::vector<Endpoint>& inputs, std::vector<Endpoint>& outputs) {
    if (!contextReady) {
        ma_backend backend = ma_backend_wasapi;
        check(ma_context_init(&backend, 1, nullptr, &context), "WASAPI");
        contextReady = true;
    }
    ma_device_info *ins, *outs;
    ma_uint32 ni, no;
    check(ma_context_get_devices(&context, &outs, &no, &ins, &ni), "WASAPI endpoints");
    auto copy = [](auto& dest, const ma_device_info* devices, unsigned count) {
        dest.clear();
        for (unsigned i = 0; i < count; ++i)
            dest.push_back({devices[i].id, wide(devices[i].name), devices[i].isDefault != 0});
    };
    copy(inputs, ins, ni);
    copy(outputs, outs, no);
}

static ma_device_config settings(ma_device_type type, const Endpoint& ep, Session* session) {
    auto cfg = ma_device_config_init(type);
    auto set = [&](auto& io) {
        io.pDeviceID = &ep.id;
        io.format = ma_format_s16;
        io.channels = channels;
        io.shareMode = ma_share_mode_shared;
    };
    if (type == ma_device_type_capture || type == ma_device_type_loopback) set(cfg.capture);
    else set(cfg.playback);
    cfg.pUserData = session;
    cfg.sampleRate = rate;
    cfg.periodSizeInMilliseconds = 20;
    return cfg;
}
void Session::monitor(const Endpoint& ep, bool loopback) {
    disarm();
    auto cfg = settings(loopback ? ma_device_type_loopback : ma_device_type_capture, ep, this);
    cfg.dataCallback = onCapture;
    check(ma_device_init(&context, &cfg, &inputDevice), "Open input");
    inputOpen = true;
    auto result = ma_device_start(&inputDevice);
    if (result != MA_SUCCESS) disarm();
    check(result, "Start input");
}
void Session::disarm() {
    if (inputOpen) ma_device_uninit(&inputDevice);
    inputOpen = false;
    peak = 0;
}
bool Session::captureLost() const {
    return (recording() && (interrupted || (backingActive && outputLost()))) || (inputOpen && (ma_device_get_state(&inputDevice) != ma_device_state_started ||
        (recording() && GetTickCount64()-heartbeat.load()>2500)));
}
std::wstring Session::format(bool out) const {
    const auto& device = out ? outputDevice : inputDevice;
    auto hz = out ? device.playback.internalSampleRate : device.capture.internalSampleRate;
    auto period = out ? device.playback.internalPeriodSizeInFrames : device.capture.internalPeriodSizeInFrames;
    auto ch = out ? device.playback.internalChannels : device.capture.internalChannels;
    return std::to_wstring(hz) + L" Гц, каналов " + std::to_wstring(ch) + L", период " + std::to_wstring(period) + L" кадров";
}
void Session::onCapture(ma_device* d, void*, const void* data, ma_uint32 frames) {
    auto& session = *static_cast<Session*>(d->pUserData);
    session.heartbeat = GetTickCount64();
    if (data && session.captureGate.load()) session.ingest(static_cast<const int16_t*>(data), frames);
}
void Session::ingest(const int16_t* data, unsigned frames) {
    int blockPeak = 0;
    for (size_t i = 0; i < frames * channels; ++i) blockPeak = std::max(blockPeak, std::abs(int(data[i])));
    // Single producer, UI clears the peak with exchange.
    int old = peak.load();
    while (old < blockPeak && !peak.compare_exchange_weak(old, blockPeak)) {}
    if (!writing || failed || limit) return;
    auto trim=std::min(frames,primeIn);
    primeIn-=trim; data+=trim*channels; frames-=trim;
    frames = std::min(frames, maxFrames - submitted);
    while (frames) {
        void* dst;
        ma_uint32 n = frames;
        ma_pcm_rb_acquire_write(&queue, &n, &dst);
        if (!n) { failed = true; return; }
        std::memcpy(dst, data, n * channels * sizeof(int16_t));
        ma_pcm_rb_commit_write(&queue, n);
        data += n * channels;
        submitted += n;
        frames -= n;
    }
    if (submitted == maxFrames) limit = true;
}

// Stage 01 writes little-endian PCM on Windows. Keep the incomplete file separate until Stop.
static bool header(FILE* f, uint32_t frames) {
    uint32_t bytes = frames * channels * 2;
    uint32_t riff = bytes + 36, fmt = 16, hz = rate, bps = rate * channels * 2;
    uint16_t pcm = 1, ch = channels, align = channels * 2, bits = 16;
    return fseek(f, 0, SEEK_SET) == 0 && fwrite("RIFF", 1, 4, f) == 4 &&
        fwrite(&riff, 4, 1, f) && fwrite("WAVEfmt ", 1, 8, f) == 8 && fwrite(&fmt, 4, 1, f) &&
        fwrite(&pcm, 2, 1, f) && fwrite(&ch, 2, 1, f) && fwrite(&hz, 4, 1, f) &&
        fwrite(&bps, 4, 1, f) && fwrite(&align, 2, 1, f) && fwrite(&bits, 2, 1, f) &&
        fwrite("data", 1, 4, f) == 4 && fwrite(&bytes, 4, 1, f);
}
void Session::beginFile(const Path& file) {
    if (writer.joinable() || std::filesystem::exists(file)) throw std::runtime_error("Take already exists");
    destination = file;
    partial = file;
    partial += L".partial";
    stream = _wfopen(partial.c_str(), L"wbx");
    if (!stream) throw std::runtime_error("Cannot create WAV.partial");
    if (!header(stream, 0)) { fclose(stream); stream = nullptr; throw std::runtime_error("Cannot write WAV header"); }
    ma_pcm_rb_reset(&queue);
    submitted = 0; failed = false; limit = false; interrupted=false;
    writing = true;
    try { writer = std::thread(&Session::drain, this); }
    catch (...) { writing = false; fclose(stream); stream = nullptr; throw; }
}
void Session::record(const Path& file) {
    if (!inputOpen || recording()) throw std::runtime_error("Prepare an audio input first");
    check(ma_device_stop(&inputDevice), "Pause meter");
    primeIn=0;
    try {
        beginFile(file);
        heartbeat=GetTickCount64();
        check(ma_device_start(&inputDevice), "Start recording");
    } catch (...) {
        disarm();
        if (recording()) finishWriter();
        throw;
    }
}
void Session::preparePerformance(std::vector<int16_t> backing) {
    playback=std::move(backing);
    cursor=0; played=false; primeIn=primeOut=primeFrames; leadRemaining=clock.bar();
}
void Session::overdub(const Path& file,const Endpoint& input,const Endpoint& output,std::vector<int16_t> backing) {
    disarm();
    stopPlaying();
    preparePerformance(std::move(backing));
    auto capture=settings(ma_device_type_capture,input,this);
    auto outputConfig=settings(ma_device_type_playback,output,this);
    capture.dataCallback=onCapture;
    outputConfig.dataCallback=onPlayback;
    capture.notificationCallback=outputConfig.notificationCallback=[](const ma_device_notification* n) {
        if (n->type==ma_device_notification_type_stopped)
            static_cast<Session*>(n->pDevice->pUserData)->signalCaptureLoss();
    };
    check(ma_device_init(&context,&capture,&inputDevice),"Open overdub input");
    inputOpen=true;
    try {
        check(ma_device_init(&context,&outputConfig,&outputDevice),"Open backing output");
        outputOpen=true;
        backingActive=true;
        captureGate=false;
        beginFile(file);
        heartbeat=GetTickCount64();
        check(ma_device_start(&inputDevice),"Start overdub input");
        check(ma_device_start(&outputDevice),"Start backing output");
    } catch (...) {
        disarm();
        stopPlaying();
        if (recording()) finishWriter();
        throw;
    }
}
bool recoverWave(const Path& destination) {
    Path part=destination; part+=L".partial";
    if (!std::filesystem::exists(part)) return false;
    auto bytes=std::filesystem::file_size(part);
    if(bytes<48) return false;
    unsigned frames=static_cast<unsigned>(std::min<uintmax_t>((bytes-44)/4,maxFrames));
    auto f=_wfopen(part.c_str(),L"rb+");
    if (!f) throw std::runtime_error("Cannot open interrupted take");
    bool ok=header(f,frames);
    if(fclose(f)!=0 || !ok) throw std::runtime_error("Cannot repair interrupted WAV");
    std::filesystem::resize_file(part,44+uintmax_t(frames)*4);
    std::filesystem::rename(part,destination);
    return true;
}
void writeWave(const Path& path,const std::vector<int16_t>& pcm) {
    FILE* f=_wfopen(path.c_str(),L"wbx");
    if (!f) throw std::runtime_error("Cannot create WAV");
    bool ok=header(f,static_cast<uint32_t>(pcm.size()/channels)) &&
        fwrite(pcm.data(),sizeof(int16_t),pcm.size(),f)==pcm.size();
    if (fclose(f)!=0 || !ok) throw std::runtime_error("Cannot write WAV");
}
void Session::drain() {
    unsigned written = 0, flushed = 0;
    // Stop first joins the capture callback, then signals writing=false.
    while (writing || ma_pcm_rb_available_read(&queue)) {
        ma_uint32 n = 8192;
        void* data;
        ma_pcm_rb_acquire_read(&queue, &n, &data);
        if (!n) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); continue; }
        auto count = fwrite(data, channels * sizeof(int16_t), n, stream);
        if (count != n) failed = true;
        written += static_cast<unsigned>(count);
        if (written-flushed>=rate) {
            if(fflush(stream)!=0) failed=true;
            flushed=written;
        }
        ma_pcm_rb_commit_read(&queue, n);
    }
    if (!header(stream, written)) failed = true;
    if (fclose(stream) != 0) failed = true;
    stream = nullptr;
}
void Session::finishWriter() {
    writing = false;
    writer.join();
    if (failed) throw std::runtime_error("Audio buffer or disk write failed; inspect .wav.partial");
    if (!submitted) {
        std::filesystem::remove(partial);
        throw std::runtime_error("No audio frames received");
    }
    std::filesystem::rename(partial, destination);
}
Path Session::stopRecording() {
    if (!recording()) throw std::runtime_error("No active recording");
    // Release capture before finalizing even if the endpoint has disappeared.
    disarm();
    if (backingActive) stopPlaying();
    finishWriter();
    return destination;
}
std::vector<int16_t> Session::readTake(const Path& file) {
    ma_decoder decoder{};
    auto config = ma_decoder_config_init(ma_format_s16, channels, rate);
    check(ma_decoder_init_file_w(file.c_str(), &config, &decoder), "Read WAV");
    std::unique_ptr<ma_decoder, decltype(&ma_decoder_uninit)> close(&decoder, ma_decoder_uninit);
    ma_uint64 frames = 0, read = 0;
    check(ma_decoder_get_length_in_pcm_frames(&decoder, &frames), "WAV length");
    if (!frames || frames > maxFrames) throw std::runtime_error("WAV length outside 1 frame to 30 minutes");
    std::vector<int16_t> pcm(static_cast<size_t>(frames) * channels);
    auto r = ma_decoder_read_pcm_frames(&decoder, pcm.data(), frames, &read);
    if (r != MA_AT_END) check(r, "Decode WAV");
    if (read != frames) throw std::runtime_error("Incomplete WAV");
    return pcm;
}
void Session::play(const Path& file, const Endpoint& ep) { play(readTake(file),ep); }
void Session::play(std::vector<int16_t> pcm, const Endpoint& ep,AudioLayer* extra,bool countIn) {
    stopPlaying();
    layer=extra;
    playback = std::move(pcm);
    primeOut=countIn?primeFrames:0;
    leadRemaining=countIn?clock.bar():0;
    cursor = 0; played = false;
    auto cfg = settings(ma_device_type_playback, ep, this);
    cfg.dataCallback = onPlayback;
    check(ma_device_init(&context, &cfg, &outputDevice), "Open output");
    outputOpen = true;
    auto r = ma_device_start(&outputDevice);
    if (r != MA_SUCCESS) stopPlaying();
    check(r, "Start output");
}
void Session::onPlayback(ma_device* d, void* buffer, const void*, ma_uint32 frames) {
    auto& self = *static_cast<Session*>(d->pUserData);
    if (!self.captureGate.load()) self.captureGate=true;
    self.render(buffer,frames);
}
void Session::render(void* buffer,unsigned frames) {
    auto* dst=static_cast<int16_t*>(buffer);
    if(primeOut){
        const auto silence=std::min(frames,primeOut);
        std::fill_n(dst,silence*channels,int16_t{});
        primeOut-=silence; frames-=silence; dst+=silence*channels;
    }
    while (frames && leadRemaining) {
        unsigned frame=clock.bar()-leadRemaining,index=clock.beatAt(frame);
        unsigned phase=frame-clock.beat(index);
        int16_t click=phase<220?int16_t((220-int(phase))*(index?12:22)*(phase%(index?40:30)<(index?20:15)?1:-1)):0;
        *dst++=click; *dst++=click;
        --frames; --leadRemaining;
    }
    if (!frames) return;
    auto n = std::min<size_t>(frames * channels, playback.size() - cursor);
    auto* out = dst;
    if (n) std::copy_n(playback.data() + cursor, n, out);
    std::fill(out + n, out + frames * channels, int16_t{});
    cursor += n;
    // Allow queued audio to drain before UI tears down the output.
    if(layer) layer->render(out,frames);
    else if (!n) played = true;
    bool click=clickEnabled.load(std::memory_order_relaxed);
    for(unsigned i=0;i<frames;++i){
        if(clickFrame>=clock.beat(clickBeat+1))++clickBeat;
        unsigned clickPhase=clickFrame-clock.beat(clickBeat);
        if(click && clickPhase<220){
            int pulse=(220-int(clickPhase))*12*(clickPhase%40<20?1:-1);
            for(unsigned ch=0;ch<channels;++ch){
                auto& sample=out[i*channels+ch];
                sample=int16_t(std::clamp(int(sample)+pulse,-32768,32767));
            }
        }
        ++clickFrame;
    }
    int highest=0;
    for(unsigned i=0;i<frames*channels;++i)highest=std::max(highest,std::abs(int(out[i])));
    int old=masterPeak.load();
    while(old<highest && !masterPeak.compare_exchange_weak(old,highest)){}

}
bool Session::playbackEnded() const {
    return outputOpen && played;
}
void Session::stopPlaying() {
    if (outputOpen) ma_device_uninit(&outputDevice);
    layer=nullptr;
    outputOpen = false; backingActive=false; captureGate=true; playback.clear();
}
}

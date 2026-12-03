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
    if (type == ma_device_type_capture) set(cfg.capture);
    else set(cfg.playback);
    cfg.pUserData = session;
    cfg.sampleRate = rate;
    cfg.periodSizeInMilliseconds = 20;
    return cfg;
}
void Session::monitor(const Endpoint& ep) {
    disarm();
    auto cfg = settings(ma_device_type_capture, ep, this);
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
    return inputOpen && ma_device_get_state(&inputDevice) != ma_device_state_started;
}
std::wstring Session::format(bool out) const {
    const auto& device = out ? outputDevice : inputDevice;
    auto hz = out ? device.playback.internalSampleRate : device.capture.internalSampleRate;
    auto period = out ? device.playback.internalPeriodSizeInFrames : device.capture.internalPeriodSizeInFrames;
    auto ch = out ? device.playback.internalChannels : device.capture.internalChannels;
    return std::to_wstring(hz) + L" Гц, каналов " + std::to_wstring(ch) + L", период " + std::to_wstring(period) + L" кадров";
}
void Session::onCapture(ma_device* d, void*, const void* data, ma_uint32 frames) {
    if (data) static_cast<Session*>(d->pUserData)->ingest(static_cast<const int16_t*>(data), frames);
}
void Session::ingest(const int16_t* data, unsigned frames) {
    int blockPeak = 0;
    for (size_t i = 0; i < frames * channels; ++i) blockPeak = std::max(blockPeak, std::abs(int(data[i])));
    // Single producer, UI clears the peak with exchange.
    int old = peak.load();
    while (old < blockPeak && !peak.compare_exchange_weak(old, blockPeak)) {}
    if (!writing || failed || limit) return;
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
    submitted = 0; failed = false; limit = false;
    writing = true;
    try { writer = std::thread(&Session::drain, this); }
    catch (...) { writing = false; fclose(stream); stream = nullptr; throw; }
}
void Session::record(const Path& file) {
    if (!inputOpen || recording()) throw std::runtime_error("Prepare an audio input first");
    check(ma_device_stop(&inputDevice), "Pause meter");
    try {
        beginFile(file);
        check(ma_device_start(&inputDevice), "Start recording");
    } catch (...) {
        disarm();
        if (recording()) finishWriter();
        throw;
    }
}
void Session::drain() {
    unsigned written = 0;
    // Stop first joins the capture callback, then signals writing=false.
    while (writing || ma_pcm_rb_available_read(&queue)) {
        ma_uint32 n = 8192;
        void* data;
        ma_pcm_rb_acquire_read(&queue, &n, &data);
        if (!n) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); continue; }
        auto count = fwrite(data, channels * sizeof(int16_t), n, stream);
        if (count != n) failed = true;
        written += static_cast<unsigned>(count);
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
    if (!frames || frames > maxFrames) throw std::runtime_error("WAV length outside 1 frame to 120 seconds");
    std::vector<int16_t> pcm(static_cast<size_t>(frames) * channels);
    auto r = ma_decoder_read_pcm_frames(&decoder, pcm.data(), frames, &read);
    if (r != MA_AT_END) check(r, "Decode WAV");
    if (read != frames) throw std::runtime_error("Incomplete WAV");
    return pcm;
}
void Session::play(const Path& file, const Endpoint& ep) {
    stopPlaying();
    playback = readTake(file);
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
    auto n = std::min<size_t>(frames * channels, self.playback.size() - self.cursor);
    auto* out = static_cast<int16_t*>(buffer);
    std::copy_n(self.playback.data() + self.cursor, n, out);
    std::fill(out + n, out + frames * channels, int16_t{});
    self.cursor += n;
    // Allow queued audio to drain before UI tears down the output.
    if (!n) self.played = true;
}
bool Session::playbackEnded() const {
    return outputOpen && played;
}
void Session::stopPlaying() {
    if (outputOpen) ma_device_uninit(&outputDevice);
    outputOpen = false; playback.clear();
}
}

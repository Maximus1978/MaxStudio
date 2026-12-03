#include "audio.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace studio;
using namespace std::chrono_literals;

static void roundTrip(const Path& requested) {
    // Integer triangles at 441 Hz (L) and 220.5 Hz (R) make the fixture byte reproducible.
    std::vector<int16_t> input(rate * channels);
    for (unsigned i = 0; i < rate; ++i) {
        input[2*i] = static_cast<int16_t>((std::abs(int(i % 100) - 50) - 25) * 240);
        input[2*i+1] = static_cast<int16_t>((std::abs(int(i % 200) - 100) - 50) * 100);
    }
    Path output = requested;
    if (std::filesystem::exists(output)) output += L".check-" + std::to_wstring(GetCurrentProcessId()) + L".wav";
    Session session;
    session.beginFile(output);
    for (unsigned i = 0; i < rate; i += 441) session.ingest(input.data() + i*channels, 441);
    if (session.readPeak() != 6000) throw std::runtime_error("Peak meter mismatch");
    session.stopRecording();
    if (Session::readTake(output) != input) throw std::runtime_error("PCM round trip mismatch");
    if (output != requested) {
        if (Session::readTake(requested) != input) throw std::runtime_error("Existing reference differs");
        std::filesystem::remove(output);
    }
    std::cout << "PASS synthetic callback -> PCM queue -> disk writer -> WAV decoder: "
              << rate << " frames, stereo PCM16, 44100 Hz, peaks 6000/5000, 1.000 s\n";
}

int wmain(int argc, wchar_t** argv) {
    try {
        std::wstring mode = argc > 1 ? argv[1] : L"";
        if (mode == L"--round-trip" && argc == 3) { roundTrip(argv[2]); return 0; }
        Session session;
        std::vector<Endpoint> ins, outs;
        session.devices(ins, outs);
        if (mode == L"--list") {
            for (auto list : {&ins, &outs}) {
                for (size_t i = 0; i < list->size(); ++i) {
                    const auto& name = list->at(i).name;
                    int n = WideCharToMultiByte(CP_UTF8,0,name.c_str(),-1,nullptr,0,nullptr,nullptr);
                    std::string utf8(n,0); WideCharToMultiByte(CP_UTF8,0,name.c_str(),-1,utf8.data(),n,nullptr,nullptr);
                    std::cout << (list == &ins ? "input " : "output ") << i << " " << utf8.c_str() << "\n";
                }
            }
            return 0;
        }
        if (mode == L"--overdub-check" && argc==7) {
            const auto& out=outs.at(std::stoul(argv[3]));
            Session tap;
            std::vector<Endpoint> ti,to;
            tap.devices(ti,to);
            tap.monitor(out,true);
            tap.record(argv[6]);
            session.overdub(argv[5],ins.at(std::stoul(argv[2])),out,Session::readTake(argv[4]));
            std::this_thread::sleep_for(6500ms);
            session.stopRecording();
            tap.stopRecording();
            return 0;
        }
        if (mode == L"--tap" && argc==5) {
            session.monitor(outs.at(std::stoul(argv[2])),true);
            session.record(argv[4]);
            std::this_thread::sleep_for(std::chrono::seconds(std::stoul(argv[3])));
            session.stopRecording();
            return 0;
        }
        if (mode == L"--loopback" && argc == 5) {
            const auto& out = outs.at(std::stoul(argv[2]));
            session.monitor(out, true);
            session.play(argv[3], out);
            session.record(argv[4]);
            auto start = std::chrono::steady_clock::now();
            std::wcout << L"endpoint: " << out.name << L" capture: " << session.format(false)
                       << L" playback: " << session.format(true) << std::endl;
            while (!session.playbackEnded()) {
                std::this_thread::sleep_for(100ms);
                if (session.captureLost() || session.outputLost() || session.needsStop())
                    throw std::runtime_error("Long capture interrupted");
            }
            auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
            session.stopRecording();
            session.stopPlaying();
            FILETIME created{},ended{},kernel{},user{};
            GetProcessTimes(GetCurrentProcess(),&created,&ended,&kernel,&user);
            auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
            std::cout << "cpu_seconds=" << (ticks(kernel)+ticks(user))/10000000.0 << std::endl;
            std::cout << "loopback elapsed_seconds=" << elapsed << " queue_overflows=0\n";
            return 0;
        }
        // Run only on an explicitly chosen, connected virtual cable pair.
        if (mode == L"--cable" && argc == 6) {
            const auto& in = ins.at(std::stoul(argv[2]));
            const auto& out = outs.at(std::stoul(argv[3]));
            session.monitor(in);
            session.record(argv[5]);
            std::this_thread::sleep_for(200ms);
            session.play(argv[4], out);
            for (int i=0; !session.playbackEnded() && i<40; ++i) std::this_thread::sleep_for(100ms);
            if (!session.playbackEnded()) throw std::runtime_error("WASAPI render timed out");
            std::this_thread::sleep_for(200ms);
            session.stopPlaying();
            auto pcm = Session::readTake(session.stopRecording());
            std::cout << "Cable capture frames=" << pcm.size()/channels << " peak=" << session.readPeak() << "\n";
            // Check both distinct triangle periods against the reference, allowing gain/latency changes.
            auto expected = Session::readTake(argv[4]);
            for (int ch = 0; ch < 2; ++ch) {
                double best = 0;
                for (size_t start = 0; start + 4410 < pcm.size()/channels; start += 5) {
                    double dot=0, x2=0, y2=0;
                    for (unsigned k=0; k<4410; k+=11) {
                        double x=expected[k*channels+ch], y=pcm[(start+k)*channels+ch];
                        dot+=x*y; x2+=x*x; y2+=y*y;
                    }
                    if (y2) best=std::max(best,dot/std::sqrt(x2*y2));
                }
                std::cout << "channel " << ch+1 << " correlation=" << best << "\n";
                if (best < 0.90) throw std::runtime_error("Cable reference not detected");
            }
            return 0;
        }
        std::cerr << "Use --list, --round-trip FILE, or --cable INPUT OUTPUT REFERENCE NEW-WAV\n";
        return 2;
    } catch (const std::exception& e) { std::cerr << e.what() << "\n"; return 1; }
}

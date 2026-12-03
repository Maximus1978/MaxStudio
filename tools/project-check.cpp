#include "project.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace studio;
constexpr unsigned songFrames=4*rate;
static void expect(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
// Plucked triad on the beat, different single notes on the offbeat.
static int16_t instrument(unsigned track,unsigned frame) {
    static const double notes[]={329.63,392.0,440.0,493.88,440.0,392.0,349.23,329.63};
    unsigned beat=frame/(rate/2), pos=frame%(rate/2);
    double t=double(pos)/rate;
    if(track && pos<rate/8) return 0;
    if(track) t-=0.125;
    double env=std::min(t*180,1.0)*std::exp(-8*t);
    double value=track?std::sin(6.2831853*notes[beat%8]*t):
        (std::sin(6.2831853*164.81*t)+std::sin(6.2831853*246.94*t))*0.5;
    return static_cast<int16_t>(std::round(4900*env*value));
}
static void record(Project& p,unsigned index,bool crash=false,bool disconnect=false) {
    p.tracks.at(index).input=L"Synthetic PCM";
    auto id=uuid();
    constexpr unsigned offset=Session::leadFrames+1764; // modelled 40 ms round trip
    p.save();
    p.stageTake(index,id,offset);
    Session audio;
    audio.preparePerformance(p.mix(index));
    Path wav=p.manifest.parent_path()/(id+L".wav");
    audio.beginFile(wav);
    std::array<int16_t,882> input{},output{};
    for(unsigned i=0;i<offset+songFrames;i+=441) {
        unsigned count=std::min(441u,offset+songFrames-i);
        for(unsigned f=0;f<count;++f)
            input[2*f]=input[2*f+1]=i+f<offset?0:instrument(index,i+f-offset);
        audio.ingest(input.data(),count);
        audio.render(output.data(),count);
        if(index) for(unsigned f=0;f<count;++f) {
            auto time=i+f;
            if(time>=Session::leadFrames && time<Session::leadFrames+songFrames)
                expect(output[2*f]==instrument(0,time-Session::leadFrames),"Wrong backing during solo");
        }
        if(disconnect && i>offset+rate) {
            audio.signalCaptureLoss();
            expect(audio.captureLost(),"Loss notification ignored");
            break;
        }
        if(i%(rate/2)==0) Sleep(10); // allow the production writer to drain
    }
    if(crash) { Sleep(100); TerminateProcess(GetCurrentProcess(),0); }
    p.finishTake(audio,index,id,offset);
}
static void verify(Project& p) {
    auto out=p.mix();
    expect(out.size()==songFrames*2,"Wrong length after reopen");
    for(unsigned f=0;f<songFrames;++f) {
        int expected=instrument(0,f)+instrument(1,f);
        expect(out[f*2]==expected && out[f*2+1]==expected,"Post-reopen samples differ");
    }
}
int wmain(int argc,wchar_t** argv) {
    try {
        expect(argc==3,"project-check --create|--verify|--interrupt|--recover FILE");
        std::wstring mode=argv[1]; Path file=argv[2];
        if(mode==L"--create" || mode==L"--interrupt" || mode==L"--disconnect") {
            auto p=Project::create(file.parent_path()/L"scratch");
            p.saveAs(file);
            record(p,0);
            p.add(); p.save();
            record(p,1,mode==L"--interrupt",mode==L"--disconnect");
            if(mode!=L"--disconnect") verify(p); p.exportMix(file.parent_path()/L"mix.wav");
        } else {
            auto p=Project::open(file);
            if(mode==L"--recover") {
                auto pcm=p.mix(0);
                expect(pcm.size()>rate*channels,"Interrupted solo missing");
                for(size_t i=0;i<pcm.size();++i) expect(pcm[i]==instrument(1,static_cast<unsigned>(i/2)),"Recovery mismatch");
                std::cout << "Recovered solo frames=" << pcm.size()/channels << "\n";
            } else {
                expect(mode==L"--verify","Unknown mode");
                verify(p);
                expect(p.mix()==Session::readTake(file.parent_path()/L"mix.wav"),"Saved export differs");
            }
        }
        std::cout<<"PASS\n"; return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
}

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
    // Both the backing and capture must exclude the stream startup interval.
    for(unsigned i=0;i<Session::primeFrames;i+=317){
        auto count=std::min(317u,Session::primeFrames-i);
        input.fill(999);
        audio.ingest(input.data(),count);
        audio.render(output.data(),count);
        expect(std::all_of(output.begin(),output.begin()+2*count,[](auto x){return !x;}),"Startup noise");
    }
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
static void editing(const Path& dir) {
    std::filesystem::create_directories(dir/L"before");
    std::filesystem::create_directories(dir/L"after");
    auto p=Project::create(dir/L"scratch");
    p.saveAs(dir/L"before"/L"EightBars.maxstudio");
    constexpr unsigned total=8*barFrames, left=2*barFrames, right=4*barFrames;
    std::vector<int16_t> original(total*channels), marker(rate*channels);
    for(unsigned f=0;f<total;++f) original[2*f]=original[2*f+1]=instrument(0,f);
    for(unsigned f=0;f<rate;++f) marker[2*f]=marker[2*f+1]=int16_t((int(f%100)-50)*75);
    writeWave(dir/L"EightBars.wav",original);writeWave(dir/L"BarFive.wav",marker);
    p.importWave(dir/L"EightBars.wav");
    auto originalClip=*p.selectedClip();
    p.saveAs(dir/L"after"/L"Edit.maxstudio");
    p.cursor=left;p.rangeEnd=right;
    auto take=uuid();
    unsigned skip=Session::leadFrames+1764;
    p.stageTake(0,take,skip);
    Session audio;
    audio.beginFile(p.media(take));
    std::array<int16_t,882> block{};
    for(unsigned i=0;i<skip+right-left+441;i+=441) {
        unsigned count=std::min<unsigned>(441,skip+right-left+441-i);
        for(unsigned f=0;f<count;++f) block[2*f]=block[2*f+1]=i+f<skip?0:instrument(1,i+f-skip);
        audio.ingest(block.data(),count);
        if(i%22050==0) Sleep(10);
    }
    p.finishTake(audio,0,take,skip);
    auto clips=p.tracks[0].clips;
    expect(clips.size()==3 && clips[0].id==originalClip.id && clips[0].length==left &&
           clips[1].start==left && clips[1].length==right-left && clips[1].offset==skip &&
           clips[2].start==right && clips[2].offset==right && clips[2].end()==total &&
           clips[0].id!=clips[2].id,"Punch intervals or identities differ");
    auto punched=p.mix();
    for(unsigned f=0;f<total;++f) {
        auto sample=f>=left && f<right?instrument(1,f-left):instrument(0,f);
        expect(punched[2*f]==sample && punched[2*f+1]==sample,"Punch PCM mismatch");
    }
    p.clipId=clips[2].id;p.edit(Edit::Move,right+rate);
    expect(p.tracks[0].clips[0].start==0 && p.selectedClip()->start==right+rate,"Independent move failed");
    p.undo();expect(p.mix()==punched,"Undo move changed playback");
    p.undo();expect(p.tracks[0].clips.size()==1 && p.tracks[0].clips[0].id==originalClip.id && p.mix()==original,"Single punch Undo failed");
    p.undo(true);expect(p.mix()==punched && p.tracks[0].clips[2].id==clips[2].id,"Punch Redo failed");
    p.clipId=clips[0].id;p.edit(Edit::Left,rate);expect(p.selectedClip()->offset==rate,"Left trim source offset");p.undo();
    p.edit(Edit::Right,rate);expect(p.selectedClip()->end()==rate,"Right trim");p.undo();
    p.edit(Edit::FadeIn,rate);p.edit(Edit::FadeOut,rate);
    auto faded=p.mix();expect(faded!=punched && faded.front()==0,"Fade failed");
    p.edit(Edit::Split,rate/2);expect(p.mix()==faded && p.tracks[0].clips.size()==4,"Split damaged fade envelope");
    p.undo();p.undo();p.undo();
    p.add();p.cursor=right;p.rangeEnd=0;p.importWave(dir/L"BarFive.wav");
    auto added=p.mix(0);
    expect(added.size()==(right+rate)*channels && std::all_of(added.begin(),added.begin()+right*channels,[](int n){return n==0;}) &&
        std::equal(marker.begin(),marker.end(),added.begin()+right*channels),"Import audible at wrong frame");
    auto mix=p.mix();p.exportMix(dir/L"after"/L"Mix.wav");
    // Full coverage, two partial overlaps, and free space. The neighbouring track must stay intact.
    p.selected=0;p.cursor=left/2;p.rangeEnd=right+rate;
    p.placeTake(0,originalClip.source,0,total);
    expect(p.tracks[0].clips.size()==3 && p.tracks[0].clips[2].offset==right+rate &&
           p.mix(0)==added,"Multi-clip overwrite affected neighbour");
    p.undo();p.cursor=total;p.rangeEnd=0;p.placeTake(0,originalClip.source,0,rate);
    expect(p.tracks[0].clips.size()==4,"Gap append failed");p.undo();
    p.cursor=0;p.rangeEnd=0;p.selected=0;p.clipId=clips[1].id;p.save();
    auto file=p.manifest;p.lock.reset();auto reopened=Project::open(file);
    expect(reopened.mix()==mix && reopened.mix()==Session::readTake(dir/L"after"/L"Mix.wav") &&
           Session::readTake(reopened.media(originalClip.source))==original,"Reopen/export/original mismatch");
    for(size_t i=0;i<clips.size();++i) {
        auto& c=reopened.tracks[0].clips[i];auto& a=clips[i];
        expect(c.id==a.id && c.source==a.source && c.start==a.start && c.offset==a.offset && c.length==a.length,"Reopened clip changed");
    }
    std::cout<<"Punch 176400..352800; 3 clips, Undo=1, restored 705600 frames; import first frame=352800; stereo mix identical\n";
}
int wmain(int argc,wchar_t** argv) {
    try {
        expect(argc==3,"project-check --create|--verify|--interrupt|--recover FILE");
        std::wstring mode=argv[1]; Path file=argv[2];
        if(mode==L"--edit") {editing(file);return 0;}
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

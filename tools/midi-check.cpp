#include "project.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace studio;
static void verify(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static bool same(const std::vector<Note>& a,const std::vector<Note>& b) {
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i) {
        auto x=a[i],y=b[i];
        if(x.start!=y.start || x.length!=y.length || x.pitch!=y.pitch || x.velocity!=y.velocity || x.channel!=y.channel)return false;
    }
    return true;
}
static void verifyInput() {
    MidiPass p;p.message(0x90,60,89,0);p.message(0x90,60,72,80);
    p.message(0xb0,64,127,90);p.message(0x80,60,0,100);p.message(0x90,60,0,140);
    verify(p.active()==2,"Sustain truncated repeated pitch");
    p.message(0xb0,64,0,180);verify(!p.active(),"Pedal release left a voice");
    p.message(0x93,67,56,200);p.finish(350);
    verify(!p.active() && same(p.notes,{{0,180,60,89},{80,100,60,72},{200,150,67,56,3}}),"Stop did not close held notes");
    MidiLayer layer;layer.prepare(Instrument::Keys,0);layer.gate(60,96,true);
    std::array<int16_t,4096> block{};layer.render(block.data(),2048);
    verify(std::any_of(block.begin(),block.end(),[](auto v){return v!=0;}),"Silent live synth");
    layer.silence();block.fill(0);layer.render(block.data(),2048);
    verify(std::all_of(block.begin(),block.end(),[](auto v){return v==0;}),"Voice remained after panic");
}
static void verifyImport(const Path& dir) {
    // Two tracks, PPQ 96. First beat 500 ms, second beat 1000 ms, running note-on with velocity zero.
    unsigned char smf[]={'M','T','h','d',0,0,0,6,0,1,0,2,0,96,
        'M','T','r','k',0,0,0,18,0,255,81,3,7,161,32,96,255,81,3,15,66,64,96,255,47,0,
        'M','T','r','k',0,0,0,12,0,144,60,90,0x81,0x40,60,0,0,255,47,0};
    auto file=dir/L"Tempo.mid";std::ofstream out(file,std::ios::binary);out.write((char*)smf,sizeof(smf));out.close();
    verify(same(readMidi(file,90),{{0,58800,60,90}}),"PPQ import did not follow project tempo");
    auto notes=readMidi(file);verify(same(notes,{{0,66150,60,90}}),"Format 1 tempo or running status lost");
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc<2)return 1;
        Path dir=Path(argv[1]);
        if(argc==2)dir/=uuid();
        std::filesystem::create_directories(dir);
        verifyInput();verifyImport(dir);
        auto p=Project::create(dir/L"scratch");p.saveAs(dir/L"Studio.maxstudio");
        p.add(Instrument::Drums);
        constexpr unsigned beat=rate/2, span=barFrames*4;
        std::vector<Note> hits,hats,bass,chords,melody;
        unsigned scale[]={48,44,46,43};
        for(unsigned i=0;i<16;++i){
            unsigned t=i*beat,root=scale[i/4];
            hits.push_back({t,beat/2,i%2?38u:36u,i%2?96u:112u,9});
            for(unsigned h=0;h<2;++h)hats.push_back({t+h*beat/2,beat/6,42,h?58u:83u,9});
            bass.push_back({t,beat*3/4,root-12+(i%4==3?7u:0u),88});
            if(i%4==0)for(unsigned pitch:{root+12,root+15,root+19})chords.push_back({t,beat*3,pitch,65});
            if(i%4==2)melody.push_back({t+beat/2,beat/2,root+26,94});
        }
        p.midiTake(0,span,hits,false);p.midiTake(0,span,hats,false);
        auto full=p.selectedClip()->notes;verify(full.size()==48,"Second drum take lost hits");
        auto kit1=p.mix();p.setSound(1);
        verify(same(full,p.selectedClip()->notes) && kit1!=p.mix(),"Kit modified pattern or failed to change sound");
        p.midiTake(beat,beat*2,{{1,900,46,109,9}},true);verify(full.size()!=p.selectedClip()->notes.size(),"Drum replace ignored");
        p.undo();verify(same(full,p.selectedClip()->notes),"Drum pass Undo incomplete");
        p.add(Instrument::Bass);
        writeMidi(dir/L"Bass.mid",bass);p.importMidi(dir/L"Bass.mid");
        verify(same(p.selectedClip()->notes,bass),"Bass MIDI import changed events");
        p.add(Instrument::Keys);p.midiTake(0,span,chords,false);p.midiTake(0,span,melody,false);
        auto keys=p.selectedClip()->notes;auto beforeReplace=p.mix();
        p.midiTake(beat,beat*2,{{0,beat,79,84}},true);
        auto sliced=p.selectedClip()->notes;
        verify(sliced.size()==keys.size()+4,"Wrong Keys replace count");
        for(auto& n:sliced) if(n.pitch!=79)verify(n.end()<=beat || n.start>=2*beat,"Old Keys note inside replace range");
        auto afterReplace=p.mix();
        for(unsigned f=0;f<span;++f)if(f<beat || f>=2*beat)
            verify(afterReplace[f*2]==beforeReplace[f*2] && afterReplace[f*2+1]==beforeReplace[f*2+1],"Replace changed PCM outside punch");
        auto saved=p.manifest;p.lock.reset();
        {auto restored=Project::open(saved);verify(restored.mix()==afterReplace,"Reopen lost note envelope");}
        // Reacquire the lock while retaining this session's undo history.
        p.lock=Project::open(saved).lock;
        p.undo();verify(same(keys,p.selectedClip()->notes),"Keys Undo did not restore chord and melody");
        p.undo(true);verify(same(sliced,p.selectedClip()->notes),"Keys Redo failed");p.undo();
        verify(same(p.tracks[1].clips[0].notes,full),"Editing Keys modified Drums");
        p.exportMix(dir/L"Band.wav");
        auto render=p.mix();auto manifest=p.manifest;p.lock.reset();auto reopened=Project::open(manifest);
        verify(render==reopened.mix() && render==Session::readTake(dir/L"Band.wav") && same(keys,reopened.selectedClip()->notes),"Reopened notes or stereo render changed");
        std::cout<<"PASS: 48 drums; 16 bass; 12 chord notes + 4 melody; 352800 stereo frames; kits, replace, undo, pedal, panic, format 1 tempo, save/open\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

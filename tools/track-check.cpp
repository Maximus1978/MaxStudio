#include "project.hpp"
#include "mix.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>

using namespace studio;
using Op=TrackEdit;
static void expect(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static std::string bytes(const Path& f){
    std::ifstream in(f,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static void reject(Project& p,size_t lane,Op op){
    auto before=bytes(p.manifest);
    bool rejected=false;
    try{p.editTrack(lane,op,L"  ");}catch(const std::runtime_error&){rejected=true;}
    expect(rejected && before==bytes(p.manifest),"Invalid command wrote to project");
}
int wmain(int argc,wchar_t** argv){
    try{
        expect(argc==2,"Missing test folder");
        Path file,source;
        std::string original;
        std::vector<int16_t> reference;
        {
            auto p=Project::create(argv[1]);file=p.manifest;
            auto input=file.parent_path()/L"input.wav";
            std::vector<int16_t> pcm(2*rate);
            for(size_t i=0;i<pcm.size();++i)pcm[i]=int16_t(i%2048);
            writeWave(input,pcm);p.importWave(input);
            auto id=p.clipId,track=p.tracks[0].id;
            source=p.media(id);original=bytes(source);
            p.cursor=9000;p.rangeEnd=40000;
            Channel channel;channel.pan=45;channel.fx.push_back(defaultSlot(Effect::Delay));p.setChannel(channel);
            reject(p,0,Op::Up);reject(p,0,Op::Down);reject(p,0,Op::Rename);
            p.editTrack(0,Op::Rename,L"  Гитара  ");
            expect(p.tracks[0].name==L"Гитара" && p.tracks[0].id==track,"Rename");
            p.undo();p.undo(true);
            p.editTrack(0,Op::Duplicate);
            auto copy=p.clipId;
            expect(p.selected==1 && copy!=id && p.tracks[1].id!=track && p.selectedClip()->source==id &&
                   p.tracks[1].channel.fx.at(0).amount[0]==25 && p.tracks[1].channel.pan==45,"Audio copy identity");
            p.edit(Edit::Left,2000);
            channel.fx[0].amount[0]=61;p.setChannel(channel);
            expect(p.tracks[0].clips[0].start==0 && p.tracks[0].channel.fx[0].amount[0]==25,"Linked copy");
            p.editTrack(1,Op::Up);
            expect(p.selected==0 && p.clipId==copy && p.cursor==9000 && p.rangeEnd==40000,"Move lost selection");
            p.editTrack(0,Op::Down);
            auto both=p.mix();
            p.editTrack(1,Op::Erase);
            expect(p.tracks.size()==1 && p.clipId==id && bytes(source)==original,"Erase destroyed source");
            p.undo();expect(p.mix()==both && p.clipId==copy,"Erase undo");
            p.undo(true);expect(p.tracks.size()==1 && bytes(source)==original,"Erase redo");
            p.add(Instrument::Drums);p.setNotes({{0,5000,36,87,9}});
            p.editTrack(1,Op::Duplicate);p.setNotes({{1000,4000,38,77,9}});
            expect(p.tracks[1].clips[0].notes[0].pitch==36 && p.selectedClip()->notes[0].pitch==38,"Linked MIDI copy");
            p.selectClip(0,id,true);p.editTrack(2,Op::Erase);
            expect(p.secondary.empty() && p.clipId==id,"Deleted secondary clip still selected");
            p.editTrack(0,Op::Erase);p.setTempo(90);
            expect(!p.hasAudioClips() && p.time.bpm==90 && bytes(source)==original,"Last audio still locks BPM");
            p.undo();p.undo();
            expect(p.time.bpm==120 && p.tracks.size()==2 && p.hasAudioClips(),"Undo after tempo change");
            reference=p.mix();
        }
        {
            auto p=Project::open(file);
            expect(p.tracks.size()==2 && p.tracks[0].name==L"Гитара" && p.mix()==reference,"Reopen changed mix");
            while(p.tracks.size()<8)p.editTrack(1,Op::Duplicate);
            reject(p,7,Op::Duplicate);
            p.editTrack(3,Op::Erase);p.add(Instrument::Keys);
            expect(p.tracks.size()==8,"Did not free a track");
            while(!p.emptyStudio)p.editTrack(0,Op::Erase);
            expect(!p.hasAudioClips() && !p.selectedClip() && !p.duration(),"Last track left content");
            p.undo();expect(!p.emptyStudio && p.tracks[0].kind==Instrument::Keys,"Last track Undo");
            p.undo(true);
        }
        auto q=Project::open(file);
        expect(q.emptyStudio && !q.duration(),"Empty project reopened with contents");
        q.add(Instrument::Bass);
        expect(q.tracks.size()==1 && q.tracks[0].kind==Instrument::Bass && !q.emptyStudio,"Placeholder leaked");
        expect(bytes(source)==original,"Missing original WAV");
        std::cout<<"Audio/MIDI track commands, Undo, capacity and reopen passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

#include "project.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace studio;
using Op=ClipCommand;
static void expect(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static std::string bytes(const Path& file){
    std::ifstream in(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static void rejected(Project& p,Op op,int lanes,int64_t delta){
    auto before=bytes(p.manifest);
    bool refused=false;
    try{p.arrangeClips(op,lanes,delta);}catch(const std::runtime_error&){refused=true;}
    expect(refused && before==bytes(p.manifest),"Rejected command mutated project");
}
int wmain(int argc,wchar_t** argv){
    try{
        expect(argc==2,"Expected scratch directory");
        auto p=Project::create(argv[1]);auto dir=p.manifest.parent_path();
        constexpr unsigned beat=rate/2,span=4*beat;
        std::vector<int16_t> audio(span*2);
        for(unsigned i=0;i<audio.size();++i)audio[i]=int16_t((i%128-64)*32);
        auto input=dir/L"reference.wav";writeWave(input,audio);
        p.add();p.add(Instrument::Bass);p.add(Instrument::Bass);p.add(Instrument::Keys);p.add(Instrument::Drums);
        for(auto& track:p.tracks)track.clips.clear();
        p.selected=0;p.cursor=0;p.importWave(input);
        auto src=p.clipId;auto hash=bytes(p.media(src));
        p.selected=2;p.cursor=beat;p.newPattern();p.setNotes({{0,span,40,85,0}});
        auto bass=p.clipId;p.selectClip(0,src,false);p.selectClip(2,bass,true);
        auto before=p.mix();p.cursor=2*beat;p.save();auto initial=bytes(p.manifest);
        p.arrangeClips(Op::Copy);expect(initial==bytes(p.manifest),"Copy wrote project");
        p.arrangeClips(Op::Split);expect(p.mix()==before,"Split retriggered sustained note");
        expect(p.tracks[0].clips.size()==2 && p.tracks[2].clips.size()==2,"Group split skipped track");
        p.undo();expect(initial==bytes(p.manifest),"Split Undo");
        p.undo(true);expect(p.mix()==before,"Split Redo");p.undo();
        rejected(p,Op::Move,2,0);
        p.arrangeClips(Op::Move,1,beat);
        expect(p.tracks[1].clips[0].id==src && p.tracks[3].clips[0].id==bass,"Move regenerated IDs");
        expect(p.tracks[3].clips[0].start-p.tracks[1].clips[0].start==beat,"Move lost spacing");
        p.undo();expect(bytes(p.manifest)==initial,"Group move Undo");
        p.arrangeClips(Op::Duplicate);expect(p.tracks[0].clips[1].start==span+beat,"Duplicate placement");
        expect(p.tracks[2].clips[1].id!=bass && p.tracks[0].clips[1].id!=src,"Copied IDs");
        auto duplicate=bytes(p.manifest);rejected(p,Op::Move,0,-int64_t(span+beat));
        p.arrangeClips(Op::Erase);expect(p.tracks[0].clips.size()==1 && p.tracks[2].clips.size()==1,"Group delete");
        p.undo();expect(bytes(p.manifest)==duplicate,"Group delete Undo");
        p.arrangeClips(Op::Cut);expect(bytes(p.media(src))==hash,"Source changed after cut");
        p.selectClip(1,L"");p.cursor=span*3;p.arrangeClips(Op::Paste);
        expect(p.tracks[1].clips[0].start==span*3 && p.tracks[3].clips[0].start==span*3+beat,"Paste relative lanes");
        auto copy=p.tracks[1].clips[0];p.selectClip(1,copy.id);
        p.edit(Edit::Left,copy.start+10);p.edit(Edit::Right,copy.end()-20);
        expect(p.tracks[0].clips[0].length==span && p.selectedClip()->length==span-30,"Trim linked copies");
        auto midiCopy=p.tracks[3].clips[0];p.selectClip(3,midiCopy.id);
        p.edit(Edit::Left,midiCopy.start+beat);p.edit(Edit::Right,midiCopy.end()-beat);
        expect(p.selectedClip()->notes[0].voiceOffset==beat && p.tracks[2].clips[0].notes[0].length==span,"MIDI crop leaked");
        p.selectClip(2,bass);rejected(p,Op::Move,2,0);rejected(p,Op::Move,3,0);
        p.arrangeClips(Op::Erase);expect(bytes(p.media(src))==hash,"Media removed");
        p.selectClip(0,src);p.selectClip(1,copy.id,true);p.save();
        auto mixed=p.mix();auto file=p.manifest;p.exportMix(dir/L"before.wav");
        p.lock.reset();auto reopened=Project::open(file);reopened.exportMix(dir/L"after.wav");
        expect(reopened.marked(src) && reopened.marked(copy.id) && reopened.mix()==mixed,"Reopen mismatch");
        expect(bytes(dir/L"before.wav")==bytes(dir/L"after.wav"),"Export mismatch");
        auto destination=dir/L"Named projects";std::filesystem::create_directory(destination);
        auto originalManifest=reopened.manifest;auto projectId=reopened.id;
        for(const auto* invalid:{L"",L"bad?",L"mix.",L"track ",L"CON",L"con .wav",L"LPT².mid",L"COM9"})
            expect(!projectNameError(invalid).empty(),"Windows-invalid name accepted");
        auto orphan=uuid()+L".wav";std::filesystem::copy_file(reopened.media(src),dir/orphan);
        reopened.saveNamed(destination,L"Вечерний джем");
        expect(reopened.manifest==destination/L"Вечерний джем"/L"Вечерний джем.maxstudio" &&
               reopened.id==projectId && std::filesystem::exists(originalManifest),"First save changed identity");
        expect(bytes(reopened.manifest.parent_path()/orphan)==hash && reopened.mix()==mixed,"Incomplete bundle");
        auto named=reopened.manifest;bool refused=false;
        try{reopened.saveNamed(destination,L"Вечерний джем");}catch(const std::exception&){refused=true;}
        expect(refused && reopened.manifest==named,"Overwrote existing project");
        auto media=reopened.media(src),hold=media;hold+=L".hold";std::filesystem::rename(media,hold);
        refused=false;
        try{reopened.saveNamed(destination,L"Interrupted");}catch(const std::exception&){refused=true;}
        std::filesystem::rename(hold,media);
        expect(refused && reopened.manifest==named && !std::filesystem::exists(destination/L"Interrupted"),"Partial Save As published");
        reopened.saveNamed(destination,L"Копия");expect(reopened.mix()==mixed && bytes(named)==bytes(reopened.manifest),"Copy changed project");
        std::cout<<"PASS Audio/Bass group Move, Paste, Cut, Copy, Duplicate, Delete, Split, trim and Undo/Redo; MIDI voice continuity, collision atomicity, ID and PCM preservation\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}

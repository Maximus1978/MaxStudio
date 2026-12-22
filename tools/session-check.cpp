#include "mix.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace studio;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static std::string bytes(const Path& file){
    std::ifstream f(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),{}};
}
int wmain(int argc,wchar_t** argv){
    try{
        check(argc==2,"missing test folder");
        auto p=Project::create(argv[1]);p.draft=true;p.beginSession();
        p.add(Instrument::Drums);p.setNotes({{0,500,36,90,9}});
        check(p.dirty(),"missing draft changes");
        auto root=p.manifest.parent_path().parent_path();
        p.saveNamed(root,uuid());
        const auto saved=bytes(p.manifest);
        auto id=p.clipId;
        check(!p.dirty(),"first save");
        p.cursor=2*barFrames;p.newPattern();
        auto second=p.clipId;
        check(p.dirty() && bytes(p.manifest)==saved && std::filesystem::exists(p.recovery()),"snapshot replaced named save");
        p.selectClip(1,id);p.cursor=barFrames+1;
        auto snapshot=bytes(p.recovery());
        for(unsigned cursor:{barFrames+1,2*barFrames,barFrames/2}){
            p.cursor=cursor;
            bool rejected=false;
            try{p.newPattern();}catch(const std::runtime_error&){rejected=true;}
            check(rejected && p.clipId==id && p.cursor==cursor && p.selectedClip()->notes.size()==1 &&
                  bytes(p.recovery())==snapshot,"conflict changed notes, selection or recovery");
        }
        p.undo();check(!p.dirty() && !std::filesystem::exists(p.recovery()),"undo to checkpoint");
        p.undo(true);check(p.clipId==id && p.tracks[1].clips.back().id==second,"conflict consumed redo");
        p.cursor=barFrames;p.newPattern();
        check(p.tracks[1].clips.size()==3 && p.selectedClip()->notes.empty(),"exact gap");
        p.undo();check(p.tracks[1].clips.size()==2,"one creation one undo");
        p.undo();p.setTempo(90);check(p.dirty(),"tempo dirty");p.undo();check(!p.dirty(),"undo tempo");
        Channel ch;ch.fx.push_back(defaultSlot(Effect::Delay));p.setChannel(ch);
        auto file=p.manifest;p.lock.reset();
        auto q=Project::open(file,true);
        check(q.restored && q.dirty() && q.tracks[1].channel.fx.size()==1,"restore after abrupt close");
        q.discardSnapshot();q.lock.reset();
        auto clean=Project::open(file,true);
        check(!clean.dirty() && clean.tracks[1].channel.fx.empty() && bytes(file)==saved,"discard");
        clean.setTempo(105);
        auto blocker=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(blocker!=INVALID_HANDLE_VALUE,"lock fixture");
        bool failed=false;
        try{clean.publish();}catch(const std::exception&){failed=true;}
        CloseHandle(blocker);
        check(failed && clean.dirty() && clean.canUndo() && bytes(file)==saved,"denied save lost state");
        clean.publish();check(!clean.dirty() && !std::filesystem::exists(clean.recovery()),"retry");
        clean.lock.reset();check(Project::open(file,true).time.bpm==105,"saved tempo");
        std::cout<<"Protected save, recovery, retry, MIDI intervals and undo passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}

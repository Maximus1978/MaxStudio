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
static void recoveryChecks(const Path& root){
    auto p=Project::create(root/uuid());
    auto id=uuid();
    writeWave(p.media(id),std::vector<int16_t>(rate*channels,32));
    p.placeTake(0,id,0,rate);p.save();
    auto file=p.manifest,snap=p.recovery(),wav=p.media(id);
    auto main=bytes(file),audio=bytes(wav);
    p.lock.reset();
    auto fresh=[&](const std::string& data){
        std::ofstream(snap,std::ios::binary)<<data;
        std::filesystem::last_write_time(snap,std::filesystem::last_write_time(file)+std::chrono::seconds(2));
    };
    auto fallback=[&]{
        auto q=Project::open(file,true);
        check(q.recoveryFailed && !q.restored && !q.dirty() && q.id==p.id && q.duration()==rate,"No saved fallback");
        check(bytes(file)==main && bytes(wav)==audio,"Open changed project or audio");
        q.discardSnapshot();
    };
    auto foreign=Project::create(root/uuid());
    auto alien=bytes(foreign.manifest);fresh(alien);fallback();
    check(bytes(snap)==alien,"Foreign snapshot deleted");
    fresh(main);
    auto handle=CreateFileW(snap.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    check(handle!=INVALID_HANDLE_VALUE,"Cannot lock snapshot");
    fallback();CloseHandle(handle);
    check(bytes(snap)==main,"Locked snapshot changed");
    fresh("truncated");fallback();
    check(bytes(snap)=="truncated","Corrupt snapshot deleted");
    {
        auto q=Project::open(file,true);
        q.add(Instrument::Keys);
        check(q.dirty() && bytes(file)==main,"Edit changed saved version");
    }
    bool preserved=false;
    for(auto& e:std::filesystem::directory_iterator(file.parent_path()))
        if(e.path().wstring().find(snap.wstring()+L".rejected-")==0)preserved=bytes(e.path())=="truncated";
    check(preserved,"Rejected snapshot overwritten by first edit");
    auto q=Project::open(file,true);
    check(q.dirty() && q.restored && !q.recoveryFailed && q.tracks.size()==2,"Fresh snapshot not restored");
    q.lock.reset();
    std::filesystem::last_write_time(snap,std::filesystem::last_write_time(file)-std::chrono::seconds(2));
    auto old=Project::open(file,true);
    check(!old.dirty() && !old.recoveryFailed && old.tracks.size()==1,"Stale snapshot applied");
}
int wmain(int argc,wchar_t** argv){
    try{
        check(argc==2,"missing test folder");
        recoveryChecks(argv[1]);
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

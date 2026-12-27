#include <map>
#include <cmath>
#include "mix.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <set>

namespace studio {
std::wstring uuid() {
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) throw std::runtime_error("Cannot create UUID");
    wchar_t text[40]{};
    StringFromGUID2(guid,text,40);
    return std::wstring(text+1,36);
}
static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
bool validId(const std::wstring& s) {
    GUID g{};
    return s.size()==36 && SUCCEEDED(CLSIDFromString((L"{"+s+L"}").c_str(),&g));
}
static void lockProject(Project& p) {
    auto file = p.manifest;
    file += L".lock";
    HANDLE h = CreateFileW(file.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    require(h!=INVALID_HANDLE_VALUE,"Project is busy or read-only");
    p.lock = std::shared_ptr<void>(h,CloseHandle);
}
void Project::add(Instrument kind) {
    Track track;track.kind=kind;
    track.name=kind==Instrument::Audio?(tracks.empty()?L"Ритм":L"Соло"):
               kind==Instrument::Drums?L"Drums":kind==Instrument::Bass?L"Bass":L"Keys";
    addTrack(std::move(track),false);
}
void Project::addTrack(Track track,bool reuseEmpty){
    reuseEmpty=reuseEmpty || emptyStudio;
    require(!reuseEmpty || (tracks.size()==1 && tracks.front().clips.empty()),"First track already contains material");
    require(tracks.size()<8 || reuseEmpty,"Eight tracks per project");
    Arrangement next=*this;
    next.emptyStudio=false;
    track.id=reuseEmpty?tracks.front().id:uuid();
    next.secondary.clear();next.clipId.clear();
    if(track.kind!=Instrument::Audio){
        require(cursor<=maxFrames-time.bar(),"No room for a MIDI pattern");
        auto id=uuid();track.clips.push_back({id,id,cursor,0,time.bar()});next.clipId=id;
    }
    if(reuseEmpty){next.tracks.front()=std::move(track);next.selected=0;}
    else{next.selected=next.tracks.size();next.tracks.push_back(std::move(track));}
    if(tracks.empty()) static_cast<Arrangement&>(*this)=std::move(next);
    else commit(std::move(next));
}
void Project::editTrack(size_t lane,TrackEdit command,std::wstring name){
    require(!emptyStudio && lane<tracks.size(),"Select an existing track");
    Arrangement next=*this;
    auto& lanes=next.tracks;
    auto& current=lanes[lane];
    if(command==TrackEdit::Rename){
        auto first=name.find_first_not_of(L" \t");
        require(first!=name.npos && name.size()<=64 && name.find_first_of(L"\r\n")==name.npos,"Invalid track name");
        name=name.substr(first,name.find_last_not_of(L" \t")-first+1);
        if(current.name==name)return;
        current.name=std::move(name);
    }else if(command==TrackEdit::Duplicate){
        require(lanes.size()<8,"Eight tracks per project");
        auto copy=current;
        copy.id=uuid();
        for(unsigned n=1;;++n){
            auto suffix=std::wstring(L" · копия")+(n==1?L"":L" "+std::to_wstring(n));
            auto length=std::min(current.name.size(),64-suffix.size());
            if(length && IS_HIGH_SURROGATE(current.name[length-1]))--length;
            copy.name=current.name.substr(0,length)+suffix;
            if(std::none_of(lanes.begin(),lanes.end(),[&](const Track& t){return t.name==copy.name;}))break;
        }
        // Clips own the editable state. Source, MIDI origins and rendered version stay immutable.
        next.secondary.clear();next.clipId.clear();
        for(auto& c:copy.clips){
            bool primary=c.id==clipId;
            c.id=uuid();
            if(primary)next.clipId=c.id;
        }
        if(next.clipId.empty() && !copy.clips.empty())next.clipId=copy.clips.front().id;
        next.selected=lane+1;
        lanes.insert(lanes.begin()+next.selected,std::move(copy));
    }else if(command==TrackEdit::Erase){
        for(auto& c:current.clips)next.secondary.erase(c.id);
        lanes.erase(lanes.begin()+lane);
        if(lanes.empty()){
            // Preserve the v6 invariant that there is always a valid current lane.
            lanes.push_back({uuid(),L"Ритм"});
            next.emptyStudio=true;
        }
        if(selected==lane){
            next.selected=std::min(lane,lanes.size()-1);
            next.secondary.clear();
            auto& clips=lanes[next.selected].clips;
            next.clipId=clips.empty()?L"":clips.front().id;
        }else if(selected>lane)--next.selected;
    }else{
        bool up=command==TrackEdit::Up;
        require(up?lane>0:lane+1<lanes.size(),"Track is at the boundary");
        auto target=up?lane-1:lane+1;
        std::swap(lanes[lane],lanes[target]);
        if(selected==lane)next.selected=target;
        else if(selected==target)next.selected=lane;
    }
    commit(std::move(next));
}
Project Project::create(const Path& parent) {
    Project p;
    p.id=uuid();
    p.manifest=parent/p.id/L"Studio.maxstudio";
    std::filesystem::create_directories(p.manifest.parent_path());
    lockProject(p);
    p.add();
    p.save();
    return p;
}
static void atomicText(const Path& manifest,const std::wostringstream& text) {
    auto value=text.str();
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    require(n>0,"Invalid project text");
    std::string bytes(n,0);
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),bytes.data(),n,nullptr,nullptr);
    Path temp=manifest; temp+=L".tmp";
    std::ofstream f(temp,std::ios::binary|std::ios::trunc);
    f.write(bytes.data(),bytes.size()); f.close();
    require(f.good() && MoveFileExW(temp.c_str(),manifest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Cannot commit project manifest");
}
static void writeChannel(std::wostream& out,const Channel& c) {
    out << c.db << ' ' << c.pan << ' ' << c.mute << ' ' << c.solo << ' ' << c.fx.size();
    for(const auto& f:c.fx)
        out << ' ' << int(f.type) << ' ' << f.bypass << ' ' << f.bankB << ' ' << f.amount[0] << ' ' << f.amount[1];
    out << L'\n';
}
static Channel readChannel(std::wistream& in) {
    Channel c;
    unsigned count=0;
    in >> c.db >> c.pan >> c.mute >> c.solo >> count;
    require(count<=8,"Invalid FX count");
    for(unsigned i=0;i<count;++i) {
        Slot f;int type=-1;
        in >> type >> f.bypass >> f.bankB >> f.amount[0] >> f.amount[1];
        require(type>=0 && type<=2,"Invalid effect type");
        f.type=Effect(type);
        c.fx.push_back(f);
    }
    require(!in.fail(),"Incomplete mixer settings");
    validate(c);
    return c;
}
std::wstring Project::document(bool position) const {
    std::wostringstream out;
    out<<L"MAXSTUDIO 6 "<<id<<L' '<<tracks.size()<<L' '<<(position?selected:0)<<L' '
       <<std::quoted(position?clipId:std::wstring{})<<L' '<<(position?cursor:0)<<L' '<<(position?rangeEnd:0)<<L' '<<time.bpm<<L' '<<time.numerator<<L' '<<time.denominator<<L'\n';
    for(const auto& t:tracks) {
        out<<t.id<<L' '<<std::quoted(t.name)<<L' '<<std::quoted(t.input)<<L' '<<t.clips.size()<<L' '<<unsigned(t.kind)<<L' '<<t.sound<<L' '<<std::quoted(t.port)<<L'\n';
        writeChannel(out,t.channel);
        for(const auto& c:t.clips) {
            out<<c.id<<L' '<<c.source<<L' '<<c.start<<L' '<<c.offset<<L' '<<c.length<<L' '
               <<c.envBegin<<L' '<<c.envEnd<<L' '<<c.fadeIn<<L' '<<c.fadeOut<<L' '<<c.captureSkip<<L' '<<c.captureLead<<L' '<<std::quoted(c.activeVersion)<<L'\n';
            if(t.kind!=Instrument::Audio) {
                out<<c.origins.size()<<L' '<<c.notes.size()<<L'\n';
                for(auto& origin:c.origins)out<<origin<<L'\n';
                for(auto& n:c.notes) {
                    out<<n.start<<L' '<<n.length<<L' '<<n.pitch<<L' '<<n.velocity<<L' '<<n.channel;
                    if(n.originalLength)out<<L' '<<n.voiceOffset<<L' '<<n.originalLength;
                    out<<L'\n';
                }
            }
        }
    }
    if(!position){out<<emptyStudio;return out.str();}
    out << bool(mixUndo) << L'\n';
    if(mixUndo) {out << mixUndo->track << L'\n';writeChannel(out,mixUndo->before);}
    out<<exchanges.size()<<L' '<<std::quoted(versionUndo)<<L'\n';
    for(const auto& x:exchanges)
        out<<x.request<<L' '<<x.track<<L' '<<x.clip<<L' '<<x.source<<L' '<<x.parent<<L' '
           <<x.start<<L' '<<x.offset<<L' '<<x.length<<L' '<<x.sourceHash<<L' '<<x.parentHash<<L' '
           <<x.fragmentHash<<L' '<<std::quoted(x.result)<<L' '<<std::quoted(x.resultHash)<<L'\n';
    // Older v6 readers accept a zero-length selection and ignore the optional suffix.
    if(emptyStudio)out<<L"SELECTION 0 EMPTY\n";
    else if(!secondary.empty()){
        out<<L"SELECTION "<<secondary.size();
        for(const auto& key:secondary)out<<L' '<<key;
        out<<L'\n';
    }
    return out.str();
}
void Project::save() const {
    std::wostringstream out;out<<document(true);
    atomicText(manifest,out);
}
void Project::beginSession(bool restoredDraft){
    interactive=true;
    savedContent=restoredDraft?std::wstring{}:document(false);
    recoveryFailed=false;
    changed=restored=restoredDraft;
}
void Project::resumeDraft(){
    Project blank;
    blank.id=id;
    blank.add();
    blank.tracks[0].id=tracks.at(0).id;
    savedContent=blank.document(false);
    interactive=true;
    changed=restored=document(false)!=savedContent;
}
void Project::discardSnapshot() const {
    if(interactive && !draft && !recoveryFailed)std::filesystem::remove(recovery());
}
void Project::preserveRejectedSnapshot(){
    // A cancelled Open must leave the candidate folder untouched. Only archive
    // the rejected snapshot when the user actually needs to reuse its path.
    if(!recoveryFailed)return;
    auto file=recovery();
    if(std::filesystem::exists(file)){
        require(std::filesystem::is_regular_file(file),"Cannot replace recovery directory");
        auto archive=file;archive+=L".rejected-"+uuid();
        std::filesystem::rename(file,archive);
    }
    recoveryFailed=false;
}
void Project::checkpoint(){
    if(!interactive){save();return;}
    const bool different=document(false)!=savedContent;
    if(draft)save();
    else if(different){
        std::wostringstream out;out<<document(true);
        preserveRejectedSnapshot();
        atomicText(recovery(),out);
    }else discardSnapshot();
    changed=different;
    if(!changed)restored=false;
}
void Project::publish(){
    auto content=document(false);
    preserveRejectedSnapshot();
    save();
    discardSnapshot();
    savedContent=std::move(content);
    changed=restored=false;
}
const Clip* Project::selectedClip() const {
    const auto& clips=tracks.at(selected).clips;
    auto it=std::find_if(clips.begin(),clips.end(),[&](auto& c){return c.id==clipId;});
    return it==clips.end()?nullptr:&*it;
}
void Project::acceptVersion(const std::wstring& request,const std::wstring& version,const std::wstring& hash) {
    Arrangement next=*this;
    auto x=std::find_if(next.exchanges.begin(),next.exchanges.end(),[&](const Exchange& e){return e.request==request;});
    require(x!=next.exchanges.end() && x->result.empty(),"Request already applied or unknown");
    for(auto& t:next.tracks)if(t.id==x->track)for(auto& c:t.clips)if(c.id==x->clip){
        require(t.kind==Instrument::Audio && c.source==x->source && c.versionId()==x->parent &&
                x->start>=c.start && x->start+x->length<=c.end() && c.offset+x->start-c.start==x->offset,
                "Clip changed since request");
        next.noteEditId.clear();next.mixUndo.reset();next.versionUndo=request;
        x->result=version;x->resultHash=hash;c.activeVersion=version;
        // Keep the receipt even in the undo state; retrying a response must never reactivate it.
        Arrangement before=*this;before.versionUndo.clear();before.exchanges=next.exchanges;
        auto original=static_cast<const Arrangement&>(*this);
        past.push_back(std::move(before));
        static_cast<Arrangement&>(*this)=std::move(next);
        try{checkpoint();}catch(...){static_cast<Arrangement&>(*this)=std::move(original);past.pop_back();throw;}
        future.clear();return;
    }
    throw std::runtime_error("Missing exchange clip");
}
bool Project::hasAudioClips() const {
    return std::any_of(tracks.begin(),tracks.end(),[](const Track& t){return t.kind==Instrument::Audio && !t.clips.empty();});
}
void Project::setTempo(unsigned bpm){
    if(bpm==time.bpm)return;
    require(!hasAudioClips(),"Tempo is locked by audio clips");
    Arrangement next=*this;
    next.time.bpm=bpm;
    require(next.time.valid(),"Tempo must be 40..240 BPM");
    // Scale endpoints, not incremental durations. Recover exact sequencer grid points first.
    auto scale=[&](unsigned frame){
        auto step=unsigned((uint64_t(frame)*time.bpm*4+MusicalTime::pulse/2)/MusicalTime::pulse);
        unsigned f=time.step(step)==frame?next.time.step(step):unsigned((uint64_t(frame)*time.bpm+bpm/2)/bpm);
        require(f<=maxFrames,"Tempo exceeds the 30 minute project limit");
        return f;
    };
    next.cursor=scale(cursor);next.rangeEnd=scale(rangeEnd);
    for(auto& t:next.tracks)for(auto& c:t.clips){
        auto start=scale(c.start),end=scale(c.end());
        require(end>start,"Tempo would collapse a clip");
        for(auto& n:c.notes){
            auto a=scale(c.start+n.start),b=scale(c.start+n.end());
            require(b>a,"Tempo would collapse a note");
            n.start=a-start;n.length=b-a;
            if(n.originalLength){
                n.voiceOffset=scale(n.voiceOffset);
                n.originalLength=std::max(scale(n.originalLength),n.voiceOffset+n.length);
                require(n.originalLength<=maxFrames,"MIDI voice outside project");
            }
        }
        c.start=start;c.length=end-start;c.offset=scale(c.offset);
        require(c.offset<=maxFrames-c.length,"MIDI clip outside source");
    }
    commit(std::move(next));
}
void Project::setChannel(size_t index,Channel channel) {
    validate(channel);
    Arrangement next=*this;
    next.mixUndo=MixUndo{tracks.at(index).id,tracks[index].channel};
    next.tracks[index].channel=std::move(channel);
    commit(std::move(next),true);
}
void Project::commit(Arrangement next,bool mixer,bool noteEdit) {
    if(next.tracks.size()!=1 || !next.tracks.front().clips.empty())next.emptyStudio=false;
    next.noteEditId=noteEdit?next.clipId:L"";
    next.versionUndo.clear();
    if(!mixer)next.mixUndo.reset();
    for(const auto& track:next.tracks) require(track.clips.size()<=65536,"Clip limit reached");
    past.push_back(*this);
    static_cast<Arrangement&>(*this)=std::move(next);
    try {checkpoint();} catch(...) {static_cast<Arrangement&>(*this)=std::move(past.back());past.pop_back();throw;}
    future.clear();
    if(past.size()>128) past.erase(past.begin());
}
bool Project::canUndo(bool redo) const {return !(redo?future:past).empty();}
bool Project::canUndoNotes(bool redo) const {
    if(clipId.empty() || !canUndo(redo))return false;
    return (redo?future.back().noteEditId:noteEditId)==clipId;
}
void Project::undo(bool redo) {
    auto& src=redo?future:past;
    auto& dst=redo?past:future;
    require(!src.empty(),"History is empty");
    dst.push_back(*this);
    static_cast<Arrangement&>(*this)=src.back();
    try {checkpoint();} catch(...) {static_cast<Arrangement&>(*this)=std::move(dst.back());dst.pop_back();throw;}
    src.pop_back();
}
void Project::placeTake(size_t index,const std::wstring& source,unsigned skip,unsigned frames) {
    require(frames>skip && cursor<maxFrames,"Empty recording interval");
    unsigned end=cursor+std::min(frames-skip,maxFrames-cursor);
    if(rangeEnd>cursor) end=std::min(end,rangeEnd);
    Arrangement next=*this;
    auto& clips=next.tracks.at(index).clips;
    std::vector<Clip> kept;
    for(const auto& c:clips) {
        if(c.end()<=cursor || c.start>=end) {kept.push_back(c);continue;}
        if(c.start<cursor) kept.push_back(cropClip(c,Instrument::Audio,c.start,cursor));
        if(c.end()>end) {
            auto right=cropClip(c,Instrument::Audio,end,c.end());
            if(c.start<cursor) right.id=uuid();
            kept.push_back(right);
        }
    }
    kept.push_back({source,source,cursor,skip,end-cursor,skip,frames,0,0,skip});
    kept.back().captureLead=skip>=time.bar()?time.bar():std::min(skip,rate*3/2);
    std::stable_sort(kept.begin(),kept.end(),[](auto& a,auto& b){return a.start<b.start;});
    clips=std::move(kept);
    next.selected=index;next.secondary.clear();next.clipId=source;
    commit(std::move(next));
}
void Project::stageTake(size_t index,const std::wstring& source,unsigned skip) const {
    require(index<tracks.size() && validId(source) && cursor<maxFrames,"Invalid recording target");
    std::wostringstream out;
    out<<L"TAKE3 "<<id<<L' '<<tracks[index].id<<L' '<<source<<L' '<<skip<<L' '<<cursor<<L' '<<rangeEnd<<L'\n';
    atomicText(pending(),out);
}
Path Project::finishTake(Session& session,size_t index,const std::wstring& source,unsigned skip) {
    auto wav=session.stopRecording();
    unsigned frames=static_cast<unsigned>((std::filesystem::file_size(wav)-44)/4);
    if(frames<=skip) {
        std::filesystem::remove(pending());
        throw std::runtime_error("Stopped during count-in; raw WAV kept, previous take retained");
    }
    placeTake(index,source,skip,frames);
    std::filesystem::remove(pending());
    return wav;
}
void Project::importWave(const Path& file) {
    auto source=uuid();
    auto path=media(source);
    std::filesystem::copy_file(file,path);
    try {
        unsigned frames=static_cast<unsigned>(Session::readTake(path).size()/channels);
        require(frames<=maxFrames-cursor,"Imported clip exceeds timeline");
        Arrangement next=*this;
        next.tracks.at(selected).clips.push_back({source,source,cursor,0,frames,0,frames});
        next.secondary.clear();next.clipId=source;
        commit(std::move(next));
    } catch(...) {std::filesystem::remove(path);throw;}
}
void Project::edit(Edit action,unsigned pos) {
    if(action==Edit::Move || action==Edit::Split){
        const auto* primary=selectedClip();require(primary!=nullptr,"Select a clip");
        if(action==Edit::Move){arrangeClips(ClipCommand::Move,0,int64_t(pos)-primary->start);return;}
        unsigned old=cursor;cursor=pos;
        try{arrangeClips(ClipCommand::Split);}catch(...){cursor=old;throw;}
        return;
    }
    Arrangement next=*this;
    auto& clips=next.tracks.at(selected).clips;
    auto it=std::find_if(clips.begin(),clips.end(),[&](auto& c){return c.id==clipId;});
    require(it!=clips.end(),"Select a clip");
    auto& c=*it;
    auto kind=next.tracks[selected].kind;
    if(kind!=Instrument::Audio && (action==Edit::Left || action==Edit::Right)){
        unsigned first=action==Edit::Left?pos:c.start;
        unsigned end=action==Edit::Right?pos:c.end();
        require(first>=c.start && end<=c.end() && first<end,"MIDI trim must stay inside the pattern");
        c=cropClip(c,kind,first,end);commit(std::move(next));return;
    }
    switch(action) {
    case Edit::Move:case Edit::Split:break; // handled by arrangeClips
    case Edit::Left: {
        require(pos<c.end() && int64_t(c.offset)+pos>=c.start,"Left edge outside source");
        unsigned end=c.end();
        c.offset=unsigned(int64_t(c.offset)+pos-c.start);
        c.start=pos;c.length=end-pos;break;
    }
    case Edit::Right: {
        require(pos>c.start && pos<=maxFrames,"Invalid right edge");
        unsigned frames=static_cast<unsigned>(Session::readTake(media(c.source)).size()/channels);
        require(pos-c.start<=frames-c.offset,"Right edge outside source");
        c.length=pos-c.start;break;
    }
    case Edit::FadeIn:
        require(pos<=c.length,"Fade exceeds clip");c.envBegin=c.offset;c.fadeIn=pos;break;
    case Edit::FadeOut:
        require(pos<=c.length,"Fade exceeds clip");c.envEnd=c.offset+c.length;c.fadeOut=pos;break;
    case Edit::Align: {
        require(c.captureSkip && pos>=c.captureLead && pos<=c.captureLead+rate/2,"Select a recorded take");
        auto offset=int64_t(c.offset)+pos-c.captureSkip;
        unsigned frames=static_cast<unsigned>(Session::readTake(media(c.source)).size()/channels);
        require(offset>=0 && offset<frames,"Offset exceeds source");
        if(c.offset+c.length==frames) c.length=frames-static_cast<unsigned>(offset);
        else c.length=std::min(c.length,frames-static_cast<unsigned>(offset));
        require(c.length<=maxFrames-c.start,"Alignment exceeds timeline");
        c.offset=static_cast<unsigned>(offset);c.captureSkip=pos;break;
    }
    }
    commit(std::move(next));
}
void Project::saveAs(const Path& file) {
    if(file==manifest || (std::filesystem::exists(file)&&std::filesystem::equivalent(file,manifest))) {save();return;}
    require(!std::filesystem::exists(file),"Choose a new project filename");
    Project next=*this;next.manifest=file;lockProject(next);
    std::set<std::wstring> sources;
    auto collect=[&](const Arrangement& a){for(auto& t:a.tracks) for(auto& c:t.clips) {if(t.kind==Instrument::Audio){sources.insert(c.source+L".wav");sources.insert(c.versionId()+L".wav");}for(auto& origin:c.origins)sources.insert(origin+L".mid");}};
    collect(*this);
    // Keep takes removed from the arrangement, including after the undo history was closed.
    // Older Save As dialogs could place multiple manifests in a single folder.
    std::set<std::wstring> looseMedia;
    bool sharedFolder=false;
    for(const auto& entry:std::filesystem::directory_iterator(manifest.parent_path())){
        const auto& path=entry.path();
        if(!_wcsicmp(path.extension().c_str(),L".maxstudio") && _wcsicmp(path.filename().c_str(),manifest.filename().c_str()))
            sharedFolder=true;
        if(validId(path.stem().wstring()) && (path.extension()==L".mid" || path.extension()==L".wav"))
            looseMedia.insert(path.filename().wstring());
    }
    if(!sharedFolder)sources.insert(looseMedia.begin(),looseMedia.end());
    for(const auto& item:clipboard){
        if(item.kind==Instrument::Audio){sources.insert(item.clip.source+L".wav");sources.insert(item.clip.versionId()+L".wav");}
        for(const auto& origin:item.clip.origins)sources.insert(origin+L".mid");
    }
    for(auto& a:past) collect(a);
    for(auto& a:future) collect(a);
    for(const auto& x:exchanges){
        sources.insert(x.source+L".wav");sources.insert(x.parent+L".wav");
        if(!x.result.empty())sources.insert(x.result+L".wav");
    }
    for(auto& s:sources) {
        auto dst=next.manifest.parent_path()/s,src=manifest.parent_path()/s;
        if(std::filesystem::exists(dst) && std::filesystem::equivalent(src,dst)) continue;
        if(std::filesystem::exists(dst)) {
            std::ifstream a(src,std::ios::binary),b(dst,std::ios::binary);
            require(a && b && std::filesystem::file_size(src)==std::filesystem::file_size(dst) &&
                std::equal(std::istreambuf_iterator<char>(a),{},std::istreambuf_iterator<char>(b)),"Different media already exists");
        } else std::filesystem::copy_file(src,dst);
    }
    next.save();*this=std::move(next);
}
std::wstring projectNameError(const std::wstring& name){
    if(name.empty())return L"Введите имя проекта.";
    if(name.size()>245)return L"Сократите имя до 245 символов.";
    if(name.back()==L'.' || name.back()==L' ')return L"Имя не может заканчиваться точкой или пробелом.";
    if(name.find_first_of(L"<>:\"/\\|?*")!=name.npos ||
       std::any_of(name.begin(),name.end(),[](wchar_t c){return c<32;}))return L"В имени есть недопустимый символ.";
    auto base=name.substr(0,name.find(L'.'));
    while(!base.empty() && base.back()==L' ')base.pop_back();
    for(auto& c:base)if(c>=L'a' && c<=L'z')c-=32;
    if(base==L"CON" || base==L"PRN" || base==L"AUX" || base==L"NUL" || base==L"CONIN$" || base==L"CONOUT$" ||
       (base.size()==4 && (base.substr(0,3)==L"COM" || base.substr(0,3)==L"LPT") &&
        std::wstring(L"123456789¹²³").find(base[3])!=std::wstring::npos))
        return L"Windows резервирует это имя. Выберите другое.";
    return {};
}
void Project::saveNamed(const Path& parent,const std::wstring& name){
    namespace fs=std::filesystem;
    require(projectNameError(name).empty(),"Invalid Windows project name");
    require(parent.is_absolute() && fs::is_directory(parent),"Choose an existing parent folder");
    auto dest=parent/name;
    require(!fs::exists(dest),"Project folder already exists");
    auto stage=parent/(L".maxstudio-"+uuid());
    require(fs::create_directory(stage),"Cannot create staging folder");
    try{
        auto filename=name+L".maxstudio";
        Project next=*this;
        next.saveAs(stage/filename);
        next.lock.reset();
        next.manifest=dest/filename;
        if(!MoveFileExW(stage.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH)){
            auto error=std::error_code(GetLastError(),std::system_category());
            throw fs::filesystem_error("Cannot publish project folder",stage,dest,error);
        }
        lockProject(next);
        next.draft=false;
        if(interactive){next.beginSession();discardSnapshot();}
        *this=std::move(next);
    }catch(...){
        std::error_code ec;fs::remove_all(stage,ec);throw;
    }
}
static std::wistringstream readText(const Path& file) {
    require(std::filesystem::file_size(file)<16*1024*1024,"Invalid manifest size");
    std::ifstream f(file,std::ios::binary);
    require(f.is_open(),"Unreadable project file");
    std::string bytes{std::istreambuf_iterator<char>(f),{}};
    require(bytes.find('\0')==std::string::npos &&
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.c_str(),-1,nullptr,0)>0,"Invalid project text");
    return std::wistringstream(wide(bytes.c_str()));
}
static Project readManifest(const Path& file,bool legacyRecovery=false) {
    Project p;p.manifest=file;
    auto in=readText(file);
    std::wstring magic;unsigned version=0,count=0;
    in>>magic>>version>>p.id>>count;
    require(magic==L"MAXSTUDIO" && (version>=1 && version<=6) && validId(p.id) && count>=1 && count<=8,"Invalid project header");
    if(version>=2) {
        in>>p.selected>>std::quoted(p.clipId)>>p.cursor>>p.rangeEnd;
        require(p.selected<count && p.cursor<=maxFrames && p.rangeEnd<=maxFrames,"Invalid selection");
    }
    if(version>=6){
        in>>p.time.bpm>>p.time.numerator>>p.time.denominator;
        require(in && p.time.valid(),"Invalid project tempo or meter");
    }
    std::set<std::wstring> tracks,clips;
    for(unsigned i=0;i<count;++i) {
        Track t;in>>t.id>>std::quoted(t.name)>>std::quoted(t.input);
        require(validId(t.id)&&tracks.insert(t.id).second,"Invalid track");
        if(version==1) {
            std::wstring source;unsigned skip=0;in>>std::quoted(source)>>skip;
            if(!source.empty()) {
                require(validId(source) && skip<=3*rate,"Invalid legacy source");
                auto wav=p.media(source);
                if(legacyRecovery && !std::filesystem::exists(wav) && !recoverWave(wav)) return {};
                unsigned n=static_cast<unsigned>(Session::readTake(wav).size()/channels);
                if(n>skip){
                    t.clips.push_back({source,source,0,skip,n-skip,skip,n,0,0,skip});
                    t.clips.back().captureLead=std::min(skip,rate*3/2);
                }
            }
        } else {
            unsigned n=0;in>>n;require(n<=65536,"Invalid clip count");
            if(version>=3) {
                unsigned kind=0;in>>kind>>t.sound>>std::quoted(t.port);
                require(kind<=3 && t.sound<=1,"Invalid instrument");t.kind=Instrument(kind);
            }
            if(version>=4)t.channel=readChannel(in);
            for(unsigned j=0;j<n;++j) {
                Clip c;in>>c.id>>c.source>>c.start>>c.offset>>c.length>>c.envBegin>>c.envEnd>>c.fadeIn>>c.fadeOut>>c.captureSkip;
                if(version>=6)in>>c.captureLead;
                else if(c.captureSkip)c.captureLead=std::min(c.captureSkip,rate*3/2);
                if(version>=5)in>>std::quoted(c.activeVersion);
                require(c.activeVersion.empty() || (t.kind==Instrument::Audio && validId(c.activeVersion) &&
                    std::filesystem::is_regular_file(p.media(c.activeVersion))),"Missing or invalid audio version");
                require(in && validId(c.id)&&clips.insert(c.id).second &&validId(c.source)&&c.length &&
                    c.length<=maxFrames && c.start<=maxFrames-c.length && c.offset<=maxFrames-c.length &&
                    c.envBegin<=maxFrames && c.envEnd<=maxFrames && c.fadeIn<=maxFrames && c.fadeOut<=maxFrames &&
                    c.captureLead<=c.captureSkip && c.captureLead<=MusicalTime{40}.bar() && c.captureSkip<=std::max(3*rate,c.captureLead+rate/2) && (t.kind!=Instrument::Audio || std::filesystem::is_regular_file(p.media(c.source))),"Invalid clip or missing source WAV");
                if(t.kind!=Instrument::Audio) {
                    unsigned sources=0,events=0;in>>sources>>events;
                    require(sources<=65536 && events<=65536,"Invalid MIDI pattern size");
                    for(unsigned s=0;s<sources;++s) {
                        std::wstring origin;in>>origin;
                        require(validId(origin) && std::filesystem::is_regular_file(file.parent_path()/(origin+L".mid")),"Missing MIDI source");
                        c.origins.push_back(origin);
                    }
                    for(unsigned k=0;k<events;++k) {
                        Note note;in>>note.start>>note.length>>note.pitch>>note.velocity>>note.channel;
                        require(in && note.length && note.length<=c.length && note.start<=c.length-note.length && note.velocity && note.velocity<=127 && note.pitch<=127 && note.channel<=15,"Invalid MIDI note");
                        std::wstring extra;std::getline(in,extra);
                        if(extra.find_first_not_of(L" \t\r")!=std::wstring::npos) {
                            std::wistringstream slice(extra);slice>>note.voiceOffset>>note.originalLength;
                            require(!slice.fail() && note.originalLength<=maxFrames &&
                                note.length<=note.originalLength && note.voiceOffset<=note.originalLength-note.length,"Invalid MIDI note slice");
                        }
                        c.notes.push_back(note);
                    }
                }
                t.clips.push_back(std::move(c));
            }
        }
        require(!in.fail(),"Incomplete track");p.tracks.push_back(std::move(t));
    }
    if(version>=4) {
        bool has=false;in>>has;require(!in.fail(),"Missing mixer history");
        if(has) {
            std::wstring track;in>>track;
            require(tracks.count(track)!=0,"Invalid mixer history");
            p.mixUndo=MixUndo{track,readChannel(in)};
        }
    }
    if(version>=5){
        unsigned n;in>>n>>std::quoted(p.versionUndo);
        require(in && n<=65536,"Invalid exchange count");
        std::set<std::wstring> requests,results;
        auto digest=[](const std::wstring& s){return s.size()==64 && s.find_first_not_of(L"0123456789abcdef")==s.npos;};
        for(unsigned i=0;i<n;++i){
            Exchange x;
            in>>x.request>>x.track>>x.clip>>x.source>>x.parent>>x.start>>x.offset>>x.length
              >>x.sourceHash>>x.parentHash>>x.fragmentHash>>std::quoted(x.result)>>std::quoted(x.resultHash);
            require(in && validId(x.request) && requests.insert(x.request).second && validId(x.track) && validId(x.clip)
                    && validId(x.source) && validId(x.parent) && x.length && x.length<=maxFrames
                    && x.start<=maxFrames-x.length && x.offset<=maxFrames-x.length && digest(x.sourceHash)
                    && digest(x.parentHash) && digest(x.fragmentHash) &&
                    (x.result.empty()?x.resultHash.empty():validId(x.result) && results.insert(x.result).second && digest(x.resultHash)),
                    "Invalid exchange record");
            p.exchanges.push_back(std::move(x));
        }
        require(p.versionUndo.empty() || requests.count(p.versionUndo),"Invalid version undo");
    }
    std::wstring marker;
    if(version>=5 && in>>marker){
        unsigned n=0;in>>n;
        require(marker==L"SELECTION" && in && n<=clips.size(),"Invalid clip selection");
        for(unsigned i=0;i<n;++i){
            std::wstring key;in>>key;
            require(clips.count(key) && key!=p.clipId && p.secondary.insert(key).second,"Invalid selected clip ID");
        }
        if(!n && in>>marker){
            require(marker==L"EMPTY" && count==1 && p.tracks.front().kind==Instrument::Audio &&
                    p.tracks.front().clips.empty() && p.clipId.empty(),"Invalid empty project");
            p.emptyStudio=true;
        }
    }
    if(version==1 && !p.tracks.front().clips.empty()) p.clipId=p.tracks.front().clips.front().id;
    return p;
}
void Project::loadUndoHistory(){
    if(!versionUndo.empty()){
        Arrangement before=*this;
        auto x=std::find_if(before.exchanges.begin(),before.exchanges.end(),[&](const Exchange& e){return e.request==versionUndo;});
        require(x!=before.exchanges.end() && !x->result.empty(),"Missing accepted version");
        bool found=false;
        for(auto& t:before.tracks)if(t.id==x->track)for(auto& c:t.clips)if(c.id==x->clip && c.versionId()==x->result){
            c.activeVersion=x->parent==c.source?L"":x->parent;found=true;
        }
        require(found,"Invalid active version history");
        before.versionUndo.clear();past.push_back(std::move(before));
    }else if(mixUndo) {
        Arrangement before=*this;
        for(auto& track:before.tracks)if(track.id==mixUndo->track)track.channel=mixUndo->before;
        before.mixUndo.reset();
        past.push_back(std::move(before));
    }
}
Project Project::open(const Path& file,bool session) {
    Project locked;locked.manifest=file;lockProject(locked);
    auto p=readManifest(file);
    p.loadUndoHistory();
    if(session){
        p.beginSession();
        const auto recovery=p.recovery();
        try{
            if(std::filesystem::exists(recovery) &&
               std::filesystem::last_write_time(recovery)>=std::filesystem::last_write_time(file)){
                require(std::filesystem::is_regular_file(recovery),"Unreadable snapshot");
                auto snapshot=readManifest(recovery);
                require(snapshot.id==p.id,"Recovery project mismatch");
                require(snapshot.clipId.empty() || snapshot.selectedClip(),"Missing selected clip");
                snapshot.loadUndoHistory();
                const bool differs=snapshot.document(false)!=p.savedContent;
                // Commit only after validating the whole snapshot, including Undo.
                static_cast<Arrangement&>(p)=std::move(static_cast<Arrangement&>(snapshot));
                p.past=std::move(snapshot.past);
                p.changed=p.restored=differs;
            }
        }catch(const std::runtime_error&){
            p.recoveryFailed=true;
        }
    }
    if(std::filesystem::exists(p.pending())) {
        auto in=readText(p.pending());
        std::wstring magic,projectId,trackId,source;in>>magic;
        if(magic==L"MAXSTUDIO") {
            auto old=readManifest(p.pending(),true);
            if(!old.id.empty()) {
                require(old.id==p.id,"Recovery project mismatch");
                static_cast<Arrangement&>(p)=std::move(static_cast<Arrangement&>(old));p.checkpoint();
            }
        } else {
            unsigned skip=0,start=0,end=0;in>>projectId>>trackId>>source>>skip>>start>>end;
            auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](auto& v){return v.id==trackId;});
            require(in && magic==L"TAKE3" && projectId==p.id && t!=p.tracks.end() && validId(source)
                    && skip<=std::max(3*rate,p.time.bar()+rate/2) && start<maxFrames && end<=maxFrames,"Invalid recovery journal");
            auto wav=p.media(source);
            if(std::none_of(t->clips.begin(),t->clips.end(),[&](auto& c){return c.source==source;}) &&
               (std::filesystem::exists(wav)||recoverWave(wav))) {
                auto frames=(std::filesystem::file_size(wav)-44)/4;
                if(frames>skip && frames<=maxFrames) {
                    p.cursor=start;p.rangeEnd=end;
                    p.placeTake(size_t(t-p.tracks.begin()),source,skip,static_cast<unsigned>(frames));
                }
            }
        }
        if(session && p.changed)p.restored=true;
        std::filesystem::remove(p.pending());
    }
    p.lock=std::move(locked.lock);return p;
}
void Project::exportMix(const Path& path) const {
    exportAudio(*this,path,{});
}
}

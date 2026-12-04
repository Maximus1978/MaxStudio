#include <map>
#include <cmath>
#include "project.hpp"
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
static bool validId(const std::wstring& s) {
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
    require(tracks.size()<8,"Eight tracks per project");
    Arrangement next=*this;
    next.selected=next.tracks.size();
    next.clipId.clear();
    next.tracks.push_back({uuid(),tracks.empty()?L"Ритм":L"Соло",L"",{}});
    if(kind!=Instrument::Audio) {
        auto& t=next.tracks.back();t.kind=kind;
        t.name=kind==Instrument::Drums?L"Drums":kind==Instrument::Bass?L"Bass":L"Keys";
        require(cursor<=maxFrames-barFrames,"No room for a MIDI pattern");
        auto id=uuid();t.clips.push_back({id,id,cursor,0,barFrames});next.clipId=id;
    }
    if(tracks.empty()) static_cast<Arrangement&>(*this)=std::move(next);
    else commit(std::move(next));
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
void Project::save() const {
    std::wostringstream out;
    out<<L"MAXSTUDIO 3 "<<id<<L' '<<tracks.size()<<L' '<<selected<<L' '
       <<std::quoted(clipId)<<L' '<<cursor<<L' '<<rangeEnd<<L'\n';
    for(const auto& t:tracks) {
        out<<t.id<<L' '<<std::quoted(t.name)<<L' '<<std::quoted(t.input)<<L' '<<t.clips.size()<<L' '<<unsigned(t.kind)<<L' '<<t.sound<<L' '<<std::quoted(t.port)<<L'\n';
        for(const auto& c:t.clips) {
            out<<c.id<<L' '<<c.source<<L' '<<c.start<<L' '<<c.offset<<L' '<<c.length<<L' '
               <<c.envBegin<<L' '<<c.envEnd<<L' '<<c.fadeIn<<L' '<<c.fadeOut<<L' '<<c.captureSkip<<L'\n';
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
    atomicText(manifest,out);
}
const Clip* Project::selectedClip() const {
    const auto& clips=tracks.at(selected).clips;
    auto it=std::find_if(clips.begin(),clips.end(),[&](auto& c){return c.id==clipId;});
    return it==clips.end()?nullptr:&*it;
}
void Project::commit(Arrangement next) {
    for(const auto& track:next.tracks) require(track.clips.size()<=65536,"Clip limit reached");
    past.push_back(*this);
    static_cast<Arrangement&>(*this)=std::move(next);
    try {save();} catch(...) {static_cast<Arrangement&>(*this)=std::move(past.back());past.pop_back();throw;}
    future.clear();
    if(past.size()>128) past.erase(past.begin());
}
bool Project::canUndo(bool redo) const {return !(redo?future:past).empty();}
void Project::undo(bool redo) {
    auto& src=redo?future:past;
    auto& dst=redo?past:future;
    require(!src.empty(),"History is empty");
    dst.push_back(*this);
    static_cast<Arrangement&>(*this)=src.back();
    try {save();} catch(...) {static_cast<Arrangement&>(*this)=std::move(dst.back());dst.pop_back();throw;}
    src.pop_back();
}
static Clip slice(Clip c,unsigned first,unsigned end) {
    c.offset+=first-c.start;
    c.start=first;
    c.length=end-first;
    return c;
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
        if(c.start<cursor) kept.push_back(slice(c,c.start,cursor));
        if(c.end()>end) {
            auto right=slice(c,end,c.end());
            if(c.start<cursor) right.id=uuid();
            kept.push_back(right);
        }
    }
    kept.push_back({source,source,cursor,skip,end-cursor,skip,frames,0,0,skip});
    std::stable_sort(kept.begin(),kept.end(),[](auto& a,auto& b){return a.start<b.start;});
    clips=std::move(kept);
    next.selected=index;next.clipId=source;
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
        next.clipId=source;
        commit(std::move(next));
    } catch(...) {std::filesystem::remove(path);throw;}
}
void Project::edit(Edit action,unsigned pos) {
    Arrangement next=*this;
    auto& clips=next.tracks.at(selected).clips;
    auto it=std::find_if(clips.begin(),clips.end(),[&](auto& c){return c.id==clipId;});
    require(it!=clips.end(),"Select a clip");
    auto& c=*it;
    switch(action) {
    case Edit::Move:
        require(pos<=maxFrames-c.length,"Move exceeds timeline");
        c.start=pos;break;
    case Edit::Split: {
        require(pos>c.start && pos<c.end(),"Split inside the clip");
        auto right=slice(c,pos,c.end());right.id=uuid();
        c=slice(c,c.start,pos);
        clips.push_back(std::move(right));break;
    }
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
        require(c.captureSkip && pos<=Session::leadFrames+rate/2,"Select a recorded take");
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
    auto collect=[&](const Arrangement& a){for(auto& t:a.tracks) for(auto& c:t.clips) {if(t.kind==Instrument::Audio)sources.insert(c.source+L".wav");for(auto& origin:c.origins)sources.insert(origin+L".mid");}};
    collect(*this);
    for(auto& a:past) collect(a);
    for(auto& a:future) collect(a);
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
static std::wistringstream readText(const Path& file) {
    require(std::filesystem::file_size(file)<16*1024*1024,"Invalid manifest size");
    std::ifstream f(file,std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(f),{}};
    return std::wistringstream(wide(bytes.c_str()));
}
static Project readManifest(const Path& file,bool legacyRecovery=false) {
    Project p;p.manifest=file;
    auto in=readText(file);
    std::wstring magic;unsigned version=0,count=0;
    in>>magic>>version>>p.id>>count;
    require(magic==L"MAXSTUDIO" && (version>=1 && version<=3) && validId(p.id) && count>=1 && count<=8,"Invalid project header");
    if(version>=2) {
        in>>p.selected>>std::quoted(p.clipId)>>p.cursor>>p.rangeEnd;
        require(p.selected<count && p.cursor<=maxFrames && p.rangeEnd<=maxFrames,"Invalid selection");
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
                if(n>skip) t.clips.push_back({source,source,0,skip,n-skip,skip,n,0,0,skip});
            }
        } else {
            unsigned n=0;in>>n;require(n<=65536,"Invalid clip count");
            if(version>=3) {
                unsigned kind=0;in>>kind>>t.sound>>std::quoted(t.port);
                require(kind<=3 && t.sound<=1,"Invalid instrument");t.kind=Instrument(kind);
            }
            for(unsigned j=0;j<n;++j) {
                Clip c;in>>c.id>>c.source>>c.start>>c.offset>>c.length>>c.envBegin>>c.envEnd>>c.fadeIn>>c.fadeOut>>c.captureSkip;
                require(in && validId(c.id)&&clips.insert(c.id).second &&validId(c.source)&&c.length &&
                    c.length<=maxFrames && c.start<=maxFrames-c.length && c.offset<=maxFrames-c.length &&
                    c.envBegin<=maxFrames && c.envEnd<=maxFrames && c.fadeIn<=maxFrames && c.fadeOut<=maxFrames &&
                    c.captureSkip<=3*rate && (t.kind!=Instrument::Audio || std::filesystem::is_regular_file(p.media(c.source))),"Invalid clip or missing source WAV");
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
    if(version==1 && !p.tracks.front().clips.empty()) p.clipId=p.tracks.front().clips.front().id;
    return p;
}
Project Project::open(const Path& file) {
    Project locked;locked.manifest=file;lockProject(locked);
    auto p=readManifest(file);
    if(std::filesystem::exists(p.pending())) {
        auto in=readText(p.pending());
        std::wstring magic,projectId,trackId,source;in>>magic;
        if(magic==L"MAXSTUDIO") {
            auto old=readManifest(p.pending(),true);
            if(!old.id.empty()) {
                require(old.id==p.id,"Recovery project mismatch");
                old.manifest=file;old.save();p=std::move(old);
            }
        } else {
            unsigned skip=0,start=0,end=0;in>>projectId>>trackId>>source>>skip>>start>>end;
            auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](auto& v){return v.id==trackId;});
            require(in && magic==L"TAKE3" && projectId==p.id && t!=p.tracks.end() && validId(source)
                    && skip<=3*rate && start<maxFrames && end<=maxFrames,"Invalid recovery journal");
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
        std::filesystem::remove(p.pending());
    }
    p.lock=std::move(locked.lock);return p;
}
std::vector<int16_t> Project::mix(int exclude,unsigned from) const {
    std::vector<int32_t> sum;
    std::map<std::wstring,std::vector<int16_t>> sources;
    for(size_t i=0;i<tracks.size();++i) {
        if(int(i)==exclude) continue;
        for(const auto& c:tracks[i].clips) {
            if(c.end()<=from) continue;
            if(tracks[i].kind!=Instrument::Audio) {
                auto pattern=renderPattern(c,tracks[i].kind,tracks[i].sound);
                sum.resize(std::max(sum.size(),size_t(c.end()-from)*channels));
                for(unsigned frame=std::max(from,c.start);frame<c.end();++frame)
                    for(unsigned ch=0;ch<channels;++ch)sum[(frame-from)*channels+ch]+=pattern[(frame-c.start)*channels+ch];
                continue;
            }
            auto [it,inserted]=sources.try_emplace(c.source);
            if(inserted) it->second=Session::readTake(media(c.source));
            auto& pcm=it->second;
            require(c.offset+c.length<=pcm.size()/channels,"Clip exceeds source");
            sum.resize(std::max(sum.size(),size_t(c.end()-from)*channels));
            for(unsigned f=std::max(c.start,from);f<c.end();++f) {
                unsigned s=c.offset+f-c.start;
                double gain=1;
                if(c.fadeIn) gain*=std::clamp((double(s)-c.envBegin)/c.fadeIn,0.,1.);
                if(c.fadeOut) gain*=std::clamp((double(c.envEnd)-1-s)/c.fadeOut,0.,1.);
                for(unsigned ch=0;ch<channels;++ch)
                    sum[(f-from)*channels+ch]+=int(std::round(pcm[s*channels+ch]*gain));
            }
        }
    }
    std::vector<int16_t> result(sum.size());
    std::transform(sum.begin(),sum.end(),result.begin(),[](auto v){return int16_t(std::clamp(v,-32768,32767));});
    return result;
}
void Project::exportMix(const Path& path) const {
    for (const auto& entry:std::filesystem::directory_iterator(manifest.parent_path())) {
        if (entry.path().extension()==L".wav" && validId(entry.path().stem().wstring()) &&
            std::filesystem::exists(path) && std::filesystem::equivalent(path,entry.path()))
            throw std::runtime_error("Choose a new file; original source is protected");
    }
    require(path.extension()==L".wav","Choose a .wav export file");
    auto pcm=mix();
    require(!pcm.empty(),"Empty project");
    Path temp=path.parent_path()/(uuid()+L".tmp");
    writeWave(temp,pcm);
    require(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Cannot commit exported WAV");
}
}

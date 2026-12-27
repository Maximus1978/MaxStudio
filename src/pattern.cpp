#include "project.hpp"
#include <stdexcept>

namespace studio {
static Clip& chosen(Arrangement& a) {
    auto& track=a.tracks.at(a.selected);
    auto it=std::find_if(track.clips.begin(),track.clips.end(),[&](auto& c){return c.id==a.clipId;});
    if(track.kind==Instrument::Audio || it==track.clips.end())throw std::runtime_error("Select a MIDI clip");
    return *it;
}
static void checkNotes(const std::vector<Note>& notes,unsigned span) {
    if(notes.size()>65536)throw std::runtime_error("MIDI note limit reached");
    for(auto& n:notes)if(!n.length || n.length>span || n.start>span-n.length || n.pitch>127 || !n.velocity || n.velocity>127 || n.channel>15)
        throw std::runtime_error("Note outside pattern");
}
const Clip* Project::patternConflict() const {
    const auto& clips=tracks.at(selected).clips;
    const Clip* first=nullptr;
    for(const auto& c:clips)
        if(c.start<cursor+time.bar() && c.end()>cursor && (!first || c.start<first->start))first=&c;
    return first;
}
void Project::newPattern() {
    if(patternConflict())throw std::runtime_error("MIDI interval is occupied");
    Arrangement next=*this;auto& t=next.tracks.at(selected);
    if(t.kind==Instrument::Audio || cursor>maxFrames-time.bar())throw std::runtime_error("Choose a MIDI track and a valid start");
    auto id=uuid();t.clips.push_back({id,id,cursor,0,time.bar()});next.secondary.clear();next.clipId=id;
    commit(std::move(next));
}
void Project::setSound(unsigned index) {
    if(index>1 || tracks.at(selected).kind==Instrument::Audio)throw std::runtime_error("Invalid instrument sound");
    Arrangement next=*this;next.tracks[selected].sound=index;commit(std::move(next));
}
void Project::setNotes(std::vector<Note> notes) {
    Arrangement next=*this;auto& c=chosen(next);checkNotes(notes,maxFrames-c.start);
    for(auto& n:notes)c.length=std::max(c.length,n.end());
    c.notes=std::move(notes);commit(std::move(next),false,true);
}
void Project::importMidi(const Path& file) {
    Arrangement next=*this;auto& t=next.tracks.at(selected);
    if(t.kind==Instrument::Audio)throw std::runtime_error("Select an instrument track");
    auto id=uuid();Clip c{id,id,cursor,0,1};c.notes=readMidi(file,time.bpm);checkNotes(c.notes,maxFrames-cursor);
    for(auto& n:c.notes)c.length=std::max(c.length,n.end());
    c.origins.push_back(id);t.clips.push_back(std::move(c));next.secondary.clear();next.clipId=id;
    auto path=manifest.parent_path()/(id+L".mid");std::filesystem::copy_file(file,path);
    try {commit(std::move(next));}catch(...){std::filesystem::remove(path);throw;}
}
void Project::midiTake(unsigned first,unsigned end,const std::vector<Note>& notes,bool replace) {
    if(first>=end || end>maxFrames || (!replace && notes.empty()))return;
    checkNotes(notes,end-first);
    Arrangement next=*this;auto& t=next.tracks.at(selected);
    if(t.kind==Instrument::Audio)throw std::runtime_error("Select a MIDI instrument");
    if(replace) for(auto& c:t.clips) {
        if(c.end()<=first || c.start>=end)continue;
        std::vector<Note> keep;
        for(auto n:c.notes) {
            unsigned a=c.start+n.start,b=a+n.length;
            if(b<=first || a>=end){keep.push_back(n);continue;}
            if(!n.originalLength)n.originalLength=n.length;
            if(a<first){auto left=n;left.length=first-a;keep.push_back(left);}
            if(b>end){n.voiceOffset+=end-a;n.start=end-c.start;n.length=b-end;keep.push_back(n);}
        }
        c.notes=std::move(keep);
    }
    auto target=std::find_if(t.clips.begin(),t.clips.end(),[&](auto& c){return c.id==clipId && c.start<=first && c.end()>=first;});
    if(target==t.clips.end()){
        auto id=uuid();t.clips.push_back({id,id,first,0,end-first});target=std::prev(t.clips.end());
    }
    target->length=std::max(target->length,end-target->start);
    for(auto n:notes){n.start+=first-target->start;target->notes.push_back(n);}
    checkNotes(target->notes,target->length);next.secondary.clear();next.clipId=target->id;
    auto origin=uuid();target->origins.push_back(origin);
    auto path=manifest.parent_path()/(origin+L".mid");
    try {writeMidi(path,notes);commit(std::move(next));}catch(...){std::filesystem::remove(path);throw;}
}
std::vector<int16_t> Project::renderPattern(const Clip& c,Instrument kind,unsigned sound) const {
    std::vector<int32_t> mono(c.length);
    for(const auto& n:c.notes) {
        auto length=voiceDuration(kind,n.pitch,n.originalLength?n.originalLength:n.length);
        for(unsigned f=0;f<n.length && n.voiceOffset+f<length;++f) {
            unsigned age=n.voiceOffset+f;
            double release=std::min(1.,double(length-1-age)/64.);
            mono[n.start+f]+=int(midiSample(kind,sound,n.pitch,n.velocity,age)*release);
        }
    }
    std::vector<int16_t> stereo(size_t(c.length)*channels);
    for(unsigned f=0;f<c.length;++f)stereo[2*f]=stereo[2*f+1]=int16_t(std::clamp(mono[f],-32768,32767));
    return stereo;
}
}

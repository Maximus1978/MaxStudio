#include "project.hpp"
#include <algorithm>
#include <stdexcept>

namespace studio {
void Project::selectClip(size_t lane,const std::wstring& key,bool toggle){
    if(!toggle || key.empty()){
        secondary.clear();selected=lane;clipId=key;return;
    }
    if(secondary.erase(key))return;
    if(key!=clipId){
        if(!clipId.empty())secondary.insert(clipId);
        selected=lane;clipId=key;return;
    }
    clipId.clear();
    if(secondary.empty())return;
    const auto next=*secondary.begin();
    for(size_t i=0;i<tracks.size();++i)
        for(const auto& c:tracks[i].clips)if(c.id==next){
            selected=i;clipId=c.id;secondary.erase(next);return;
        }
}

std::vector<ClipItem> Project::markedClips() const {
    std::vector<ClipItem> items;
    for(size_t lane=0;lane<tracks.size();++lane)
        for(const auto& clip:tracks[lane].clips)
            if(marked(clip.id))items.push_back({lane,tracks[lane].kind,clip});
    return items;
}

struct Placement {int lane;int64_t time;};
static Placement placement(ClipCommand command,const std::vector<ClipItem>& items,const Project& p,Placement move){
    if(command==ClipCommand::Move)return move;
    unsigned first=maxFrames,last=0;size_t top=items.front().lane;
    for(const auto& item:items){
        first=std::min(first,item.clip.start);last=std::max(last,item.clip.end());top=std::min(top,item.lane);
    }
    if(command==ClipCommand::Duplicate)return {0,int64_t(last)-first};
    return {int(p.selected)-int(top),int64_t(p.cursor)-first};
}

static std::string validateGroup(ClipCommand command,const std::vector<ClipItem>& items,const Project& p,Placement delta){
    if(items.empty())return command==ClipCommand::Paste?"Буфер клипов пуст":"Сначала выделите клип";
    if(command==ClipCommand::Split){
        for(const auto& item:items)
            if(item.clip.start<p.cursor && p.cursor<item.clip.end())return {};
        return "Поместите курсор внутрь выделенного клипа";
    }
    if(command!=ClipCommand::Move && command!=ClipCommand::Paste && command!=ClipCommand::Duplicate)return {};
    for(const auto& item:items){
        int dest=int(item.lane)+delta.lane;
        if(dest<0 || dest>=int(p.tracks.size()))return "Группа выходит за пределы дорожек";
        const auto& track=p.tracks[dest];
        if(track.kind!=item.kind)return "Нужна дорожка того же типа";
        int64_t begin=int64_t(item.clip.start)+delta.time,end=begin+item.clip.length;
        if(begin<0 || end>maxFrames)return "Группа выходит за пределы таймлайна";
        for(const auto& other:track.clips)
            if(!(command==ClipCommand::Move && p.marked(other.id)) && begin<other.end() && other.start<end)
                return "На месте назначения уже есть клип";
    }
    return {};
}

std::string Project::clipError(ClipCommand command,int laneDelta,int64_t timeDelta) const {
    auto selection=command==ClipCommand::Paste?std::vector<ClipItem>{}:markedClips();
    const auto& items=command==ClipCommand::Paste?clipboard:selection;
    Placement delta{laneDelta,timeDelta};
    if(!items.empty())delta=placement(command,items,*this,delta);
    return validateGroup(command,items,*this,delta);
}

Clip cropClip(Clip clip,Instrument kind,unsigned first,unsigned end){
    unsigned skip=first-clip.start,limit=end-clip.start;
    if(kind!=Instrument::Audio){
        std::vector<Note> notes;
        for(auto note:clip.notes){
            unsigned a=std::max(note.start,skip),b=std::min(note.end(),limit);
            if(a>=b)continue;
            if(!note.originalLength)note.originalLength=note.length;
            note.voiceOffset+=a-note.start;note.start=a-skip;note.length=b-a;
            notes.push_back(note);
        }
        clip.notes=std::move(notes);
    }
    clip.offset+=skip;clip.start=first;clip.length=end-first;
    return clip;
}

void Project::arrangeClips(ClipCommand command,int laneDelta,int64_t timeDelta){
    auto items=command==ClipCommand::Paste?clipboard:markedClips();
    Placement delta{laneDelta,timeDelta};
    if(!items.empty())delta=placement(command,items,*this,delta);
    auto error=validateGroup(command,items,*this,delta);
    if(!error.empty())throw std::runtime_error(error);
    if(command==ClipCommand::Copy){clipboard=std::move(items);return;}
    if(command==ClipCommand::Move && !delta.time && !delta.lane)return;
    Arrangement next=*this;
    if(command==ClipCommand::Split){
        for(auto& t:next.tracks){
            std::vector<Clip> rightParts;
            for(auto& c:t.clips)if(marked(c.id) && c.start<cursor && cursor<c.end()){
                auto right=cropClip(c,t.kind,cursor,c.end());
                right.id=uuid();next.secondary.insert(right.id);
                rightParts.push_back(std::move(right));c=cropClip(c,t.kind,c.start,cursor);
            }
            t.clips.insert(t.clips.end(),rightParts.begin(),rightParts.end());
        }
    }else{
        if(command!=ClipCommand::Paste && command!=ClipCommand::Duplicate)
            for(auto& t:next.tracks)t.clips.erase(std::remove_if(t.clips.begin(),t.clips.end(),
                [&](const Clip& c){return marked(c.id);}),t.clips.end());
        next.secondary.clear();next.clipId.clear();
        if(command!=ClipCommand::Cut && command!=ClipCommand::Erase){
            for(const auto& item:items){
                auto c=item.clip;
                size_t dest=size_t(int(item.lane)+delta.lane);
                if(command!=ClipCommand::Move)c.id=uuid();
                c.start=unsigned(int64_t(c.start)+delta.time);
                if(next.clipId.empty() || item.clip.id==clipId){
                    if(!next.clipId.empty())next.secondary.insert(next.clipId);
                    next.clipId=c.id;next.selected=dest;
                }else next.secondary.insert(c.id);
                next.tracks[dest].clips.push_back(std::move(c));
            }
        }
    }
    std::set<size_t> changed;
    for(const auto& item:items){
        if(command!=ClipCommand::Paste && command!=ClipCommand::Duplicate)changed.insert(item.lane);
        if(command==ClipCommand::Paste || command==ClipCommand::Duplicate || command==ClipCommand::Move)
            changed.insert(size_t(int(item.lane)+delta.lane));
    }
    for(auto lane:changed){auto& t=next.tracks[lane];std::stable_sort(t.clips.begin(),t.clips.end(),
        [](const Clip& a,const Clip& b){return a.start<b.start;});}
    commit(std::move(next));
    if(command==ClipCommand::Cut)clipboard=std::move(items);
}
}

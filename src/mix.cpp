#include "mix.hpp"
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>

namespace studio {
std::pair<int,int> limits(Effect type) {
    switch(type) {
    case Effect::EQ:return {-12,12};
    case Effect::Compressor:return {-40,0};
    case Effect::Delay:return {0,75};
    }
    throw std::runtime_error("Unknown effect");
}
Slot defaultSlot(Effect type) {
    int a=type==Effect::EQ?3:type==Effect::Compressor?-18:25;
    return {type,false,false,{a,a}};
}
void validate(const Channel& c) {
    if(c.db< -60 || c.db>12 || std::abs(double(c.pan))>100 || c.fx.size()>8)
        throw std::runtime_error("Mixer setting outside limits");
    for(const auto& f:c.fx) {
        auto [lo,hi]=limits(f.type);
        for(int x:f.amount)if(x<lo || x>hi)throw std::runtime_error("FX parameter outside limits");
    }
}
unsigned Project::duration() const {
    unsigned end=0;
    for(auto& t:tracks)for(auto& c:t.clips)end=std::max(end,c.end());
    return end;
}
namespace {
constexpr unsigned chunk=512, delayFrames=rate/4;
struct DSP {
    Effect type{};
    bool bypass=false;
    float value=0;
};
struct Strip {
    std::array<DSP,8> fx{};
    unsigned count=0;
    bool mute=false,solo=false;
    float gain[2]{1,1};
};
Strip configure(const Channel& c) {
    Strip s;s.mute=c.mute;s.solo=c.solo;
    float gain=std::pow(10.f,c.db/20.f);
    s.gain[0]=gain*(1-std::max(c.pan,0)/100.f);
    s.gain[1]=gain*(1+std::min(c.pan,0)/100.f);
    for(auto& f:c.fx) {
        int v=f.amount[f.bankB];
        float param=f.type==Effect::Delay?v/100.f:std::pow(10.f,v/20.f);
        s.fx[s.count++]={f.type,f.bypass,param};
    }
    return s;
}
struct Memory {
    float low[2]{};
    std::vector<float> delay=std::vector<float>(delayFrames*2);
    unsigned index=0, filled=0;
    void reset(){low[0]=low[1]=0;index=filled=0;}
    void process(const DSP& fx,float* pair) {
        for(unsigned ch=0;ch<2;++ch) {
            float& x=pair[ch];
            switch(fx.type) {
            case Effect::EQ:
                low[ch]+=0.13279f*(x-low[ch]); // one-pole split at 1 kHz
                x+=(fx.value-1)*(x-low[ch]);break;
            case Effect::Compressor: {
                float magnitude=std::abs(x),threshold=fx.value*32768;
                if(magnitude>threshold)x=std::copysign(threshold+(magnitude-threshold)*.25f,x);
                break;
            }
            case Effect::Delay: {
                auto& past=delay[index*2+ch];
                float dry=x;
                if(filled==delayFrames)x+=fx.value*past;
                past=dry;break;
            }
            }
        }
        if(fx.type==Effect::Delay){index=(index+1)%delayFrames;filled=std::min(filled+1,delayFrames);}
    }
};
struct Voice {
    Clip clip;
    std::shared_ptr<const std::vector<int16_t>> pcm;
    bool midi=false;
};
struct Lane {
    std::vector<Voice> clips;
    Strip strip;
    std::array<Memory,8> state;
    unsigned generation=0;
};
}
struct Mixer::Impl {
    std::vector<Lane> lanes;
    std::array<Strip,8> next{};
    std::array<unsigned,8> generation{};
    std::mutex settings;
    unsigned pos=0,end;
    int exclude,only;
    std::atomic<bool> finished{false};
    Impl(const Project& p,unsigned stop,int skip,int stem):lanes(p.tracks.size()),end(stop),exclude(skip),only(stem) {
        std::map<std::wstring,std::shared_ptr<const std::vector<int16_t>>> sources;
        for(size_t i=0;i<lanes.size();++i) {
            auto& t=p.tracks[i];auto& lane=lanes[i];
            next[i]=lane.strip=configure(t.channel);
            if(int(i)==skip || (stem>=0 && int(i)!=stem))continue;
            for(auto& c:t.clips) {
                if(c.start>=stop)continue;
                bool midi=t.kind!=Instrument::Audio;
                std::shared_ptr<const std::vector<int16_t>> pcm;
                if(midi)pcm=std::make_shared<std::vector<int16_t>>(p.renderPattern(c,t.kind,t.sound));
                else {
                    auto& data=sources[c.versionId()];
                    if(!data)data=std::make_shared<std::vector<int16_t>>(Session::readTake(p.media(c.versionId())));
                    pcm=data;
                }
                if((uint64_t(midi?0:c.offset)+c.length)*2>pcm->size())throw std::runtime_error("Clip exceeds source");
                lane.clips.push_back({c,pcm,midi});
            }
        }
    }
    void refresh() {
        std::unique_lock<std::mutex> lock(settings,std::try_to_lock);
        if(!lock)return;
        for(size_t i=0;i<lanes.size();++i){
            auto& lane=lanes[i];
            if(generation[i]!=lane.generation){
                for(auto& state:lane.state)state.reset();
                lane.generation=generation[i];
            }
            lane.strip=next[i];
        }
    }
    void process(float* out,unsigned count) {
        std::fill_n(out,count*2,0.f);
        bool solo=std::any_of(lanes.begin(),lanes.end(),[](auto& l){return l.strip.solo;});
        for(size_t i=0;i<lanes.size();++i) {
            auto& l=lanes[i];auto& strip=l.strip;
            if(int(i)==exclude || (only>=0 && int(i)!=only))continue;
            std::array<float,chunk*2> dry{};
            for(auto& v:l.clips){
                const auto& c=v.clip;
                unsigned first=std::max(pos,c.start),last=std::min(pos+count,c.end());
                for(unsigned f=first;f<last;++f) {
                    unsigned src=f-c.start+(v.midi?0:c.offset);
                    double env=1;
                    if(!v.midi && c.fadeIn)env*=std::clamp((double(src)-c.envBegin)/c.fadeIn,0.,1.);
                    if(!v.midi && c.fadeOut)env*=std::clamp((double(c.envEnd)-1-src)/c.fadeOut,0.,1.);
                    for(unsigned ch=0;ch<2;++ch)dry[(f-pos)*2+ch]+=float(std::round((*v.pcm)[src*2+ch]*env));
                }
            }
            bool audible=!strip.mute && (!solo || strip.solo);
            for(unsigned f=0;f<count;++f) {
                float* pair=dry.data()+f*2;
                for(unsigned j=0;j<strip.count;++j)if(!strip.fx[j].bypass)l.state[j].process(strip.fx[j],pair);
                if(audible)for(unsigned ch=0;ch<2;++ch)out[f*2+ch]+=pair[ch]*strip.gain[ch];
            }
        }
        pos+=count;
    }
};
Mixer::Mixer(const Project& p,unsigned from,unsigned end,int exclude,int only):
    engine(std::make_unique<Impl>(p,end,exclude,only)) {
    // Warm the delay and EQ with the same preceding material as full playback.
    if(std::none_of(p.tracks.begin(),p.tracks.end(),[](auto& t){return !t.channel.fx.empty();}))
        engine->pos=std::min(from,end);
    std::array<float,chunk*2> skip{};
    while(engine->pos<std::min(from,end))block(skip.data(),std::min(chunk,from-engine->pos));
}
Mixer::~Mixer()=default;
void Mixer::channel(size_t i,const Channel& c) {
    validate(c);auto next=configure(c);
    std::lock_guard<std::mutex> lock(engine->settings);auto& old=engine->next.at(i);
    bool reset=old.count!=next.count;
    for(unsigned j=0;j<next.count;++j)reset|=old.fx[j].type!=next.fx[j].type || old.fx[j].bypass!=next.fx[j].bypass;
    if(reset)++engine->generation[i];
    old=next;
}
unsigned Mixer::block(float* out,unsigned frames) {
    engine->refresh();
    unsigned n=std::min(frames,engine->end-engine->pos);
    for(unsigned offset=0;offset<n;offset+=chunk)engine->process(out+offset*2,std::min(chunk,n-offset));
    return n;
}
bool Mixer::ended() const {return engine->finished;}
void Mixer::render(int16_t* out,unsigned frames) {
    std::array<float,chunk*2> pcm{};
    while(frames) {
        unsigned count=std::min(frames,chunk),n=block(pcm.data(),count);
        for(unsigned j=0;j<n*2;++j)out[j]=int16_t(std::round(std::clamp(pcm[j],-32768.f,32767.f)));
        std::fill(out+n*2,out+count*2,int16_t{});
        if(n<count)engine->finished=true;
        out+=count*2;frames-=count;
    }
}
std::vector<int16_t> Project::mix(int exclude,unsigned from) const {
    unsigned end=0;
    for(size_t i=0;i<tracks.size();++i)if(int(i)!=exclude)
        for(auto& c:tracks[i].clips)end=std::max(end,c.end());
    if(from>=end)return {};
    Mixer mix(*this,from,end,exclude);
    std::vector<int16_t> pcm(size_t(end-from)*2);
    mix.render(pcm.data(),end-from);
    return pcm;
}
}

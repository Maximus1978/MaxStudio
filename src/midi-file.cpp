#include "midi.hpp"
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <tuple>

namespace studio {
namespace {
void need(bool ok){if(!ok) throw std::runtime_error("Invalid or unsupported Standard MIDI File");}
struct Reader {
    const std::vector<unsigned char>& data;
    size_t pos,end;
    unsigned byte(){need(pos<end);return data[pos++];}
    unsigned big(unsigned n){unsigned v=0;while(n--)v=(v<<8)|byte();return v;}
    unsigned variable(){
        unsigned v=0;
        for(int i=0;i<4;++i){auto b=byte();v=(v<<7)|(b&127);if(b<128)return v;}
        throw std::runtime_error("Invalid MIDI delta");
    }
    void skip(unsigned n){need(n<=end-pos);pos+=n;}
};
struct Event {uint64_t tick;unsigned track,status,key,value,tempo;};
void var(std::vector<unsigned char>& dst,unsigned n) {
    unsigned char bytes[4];unsigned used=0;
    do{bytes[used++]=n&127;n>>=7;}while(n);
    while(used){--used;dst.push_back(bytes[used]|(used?128:0));}
}
}
std::vector<Note> readMidi(const Path& path,unsigned projectBpm) {
    need(std::filesystem::file_size(path)<=8*1024*1024);
    std::ifstream f(path,std::ios::binary);
    std::vector<unsigned char> data{std::istreambuf_iterator<char>(f),{}};
    Reader r{data,0,data.size()};
    need(r.big(4)==0x4d546864);auto header=r.big(4);need(header>=6);
    auto format=r.big(2),count=r.big(2),division=r.big(2);
    need(format<=1 && count && count<=256 && (format || count==1) && division && division<0x8000);
    r.skip(header-6);
    std::vector<Event> events;
    for(unsigned track=0;track<count;++track) {
        need(r.big(4)==0x4d54726b);auto length=r.big(4);need(length<=r.end-r.pos);
        Reader s{data,r.pos,r.pos+length};r.skip(length);
        uint64_t tick=0;unsigned running=0;
        while(s.pos<s.end) {
            tick+=s.variable();
            unsigned status=s.byte();
            if(status<128){need(running!=0);--s.pos;status=running;}
            if(status==255) {
                running=0;auto type=s.byte(),n=s.variable();
                if(type==81){need(n==3);auto tempo=s.big(3);need(tempo>0);events.push_back({tick,track,0,0,0,tempo});}
                else {s.skip(n);if(type==47)break;}
            } else if(status==240 || status==247){running=0;s.skip(s.variable());}
            else {
                need(status>=128 && status<240);running=status;
                unsigned type=status>>4,key=s.byte(),value=(type==12||type==13)?0:s.byte();
                need(key<128 && value<128);
                if(type==8 || type==9 || type==11) events.push_back({tick,track,status,key,value,0});
            }
            need(events.size()<250000);
        }
        events.push_back({tick,track,255,0,0,0});
    }
    std::stable_sort(events.begin(),events.end(),[](auto& a,auto& b){return a.tick<b.tick;});
    unsigned tempo=500000;uint64_t last=0;double frames=0;
    std::vector<MidiPass> passes(count);
    for(auto& e:events) {
        // Import PPQ positions on the project grid. Standalone decoding follows the SMF tempo map.
        if(projectBpm)frames=double(e.tick)*MusicalTime::pulse/(double(division)*projectBpm);
        else frames+=double(e.tick-last)*tempo*rate/(double(division)*1000000.);
        need(frames<=maxFrames);last=e.tick;
        unsigned frame=unsigned(std::llround(frames));
        if(e.tempo)tempo=e.tempo;
        else if(e.status==255)passes[e.track].finish(frame);
        else passes[e.track].message(e.status,e.key,e.value,frame);
    }
    std::vector<Note> notes;
    for(auto& pass:passes)notes.insert(notes.end(),pass.notes.begin(),pass.notes.end());
    need(!notes.empty() && notes.size()<=65536);
    std::stable_sort(notes.begin(),notes.end(),[](auto& a,auto& b){return a.start<b.start;});
    return notes;
}
void writeMidi(const Path& path,const std::vector<Note>& notes) {
    using Edge=std::tuple<unsigned,unsigned,unsigned,unsigned>;
    std::vector<Edge> edges;
    for(auto& n:notes) {
        edges.emplace_back(n.start,0x90|n.channel,n.pitch,n.velocity);
        edges.emplace_back(n.end(),0x80|n.channel,n.pitch,0);
    }
    std::sort(edges.begin(),edges.end()); // Releases precede attacks at the same tick.
    std::vector<unsigned char> body;unsigned last=0;
    for(auto [time,status,pitch,vel]:edges){
        var(body,time-last);last=time;body.insert(body.end(),{(unsigned char)status,(unsigned char)pitch,(unsigned char)vel});
    }
    body.insert(body.end(),{0,255,47,0});
    std::vector<unsigned char> header={'M','T','h','d',0,0,0,6,0,0,0,1,0x56,0x22,'M','T','r','k'}; // PPQ 22050, default tempo 120.
    for(int shift=24;shift>=0;shift-=8)header.push_back((body.size()>>shift)&255);
    std::ofstream f(path,std::ios::binary);
    f.write((const char*)header.data(),header.size());f.write((const char*)body.data(),body.size());f.close();
    if(!f)throw std::runtime_error("Cannot save MIDI source");
}
}

#include "midi.hpp"
#include <cmath>

namespace studio {
void MidiPass::close(size_t index,unsigned time) {
    auto n=held[index].note;
    if(time>n.start) {n.length=time-n.start;notes.push_back(n);}
    held.erase(held.begin()+index);
}
void MidiPass::message(unsigned status,unsigned key,unsigned value,unsigned frame) {
    if(key>127 || value>127 || frame>maxFrames) return;
    unsigned channel=status&15,type=status&0xf0;
    if(type==0x90 && value) {
        held.push_back({{frame,1,key,value,channel},false});
    } else if(type==0x80 || (type==0x90 && !value)) {
        auto it=std::find_if(held.begin(),held.end(),[&](auto& h){return !h.released && h.note.pitch==key && h.note.channel==channel;});
        if(it!=held.end()) {
            if(pedal[channel]) it->released=true;
            else close(size_t(it-held.begin()),frame);
        }
    } else if(type==0xb0 && (key==64 || key==120 || key==123)) {
        pedal[channel]=key==64 && value>=64;
        if(!pedal[channel]) for(size_t i=held.size();i>0;--i) {
            auto& h=held[i-1];
            if(h.note.channel==channel && (key!=64 || h.released)) close(i-1,frame);
        }
    }
}
void MidiPass::finish(unsigned frame) {
    while(!held.empty()) close(held.size()-1,frame);
    pedal.fill(false);
    std::stable_sort(notes.begin(),notes.end(),[](auto& a,auto& b){return a.start<b.start;});
}
unsigned MidiPass::velocity(unsigned pitch) const {
    for(auto it=held.rbegin();it!=held.rend();++it) if(it->note.pitch==pitch) return it->note.velocity;
    return 0;
}
unsigned voiceDuration(Instrument kind,unsigned pitch,unsigned held) {
    if(kind!=Instrument::Drums) return held;
    unsigned limit=(pitch==42 || pitch==44)?rate/9:rate/3;
    return std::min(held,limit);
}
int midiSample(Instrument kind,unsigned preset,unsigned pitch,unsigned velocity,unsigned age) {
    static const auto frequencies=[] {
        std::array<double,128> hz{};
        for(unsigned k=0;k<128;++k) hz[k]=440*std::pow(2.,(int(k)-69)/12.);
        return hz;
    }();
    double t=double(age)/rate, phase=6.283185307*frequencies[pitch]*t;
    double signal;
    if(kind==Instrument::Drums) {
        uint32_t bits=(age+1u)*2654435761u;bits^=bits>>16;bits*=2246822519u;
        double noise=(double(bits>>8)/8388608.-1.);
        bool kick=pitch==35 || pitch==36, snare=pitch==38 || pitch==40;
        double tone=std::sin(6.283185307*((preset?68.:49.)*t+1.8*(1-std::exp(-t*38))));
        signal=kick?tone*std::exp(-t*(preset?22:15)):
            snare?(noise*.7+std::sin(phase*.85)*.3)*std::exp(-t*(preset?24:16)):
            (noise*.65+std::sin(t*(preset?27800:33500))*.35)*std::exp(-t*(pitch==46?13:44));
    } else {
        double harmonics=kind==Instrument::Bass?
            (.72*std::sin(phase)+.28*std::sin(phase*(preset?3:2))):
            (.65*std::sin(phase)+.25*std::sin(2*phase)+.10*std::sin(phase*(preset?6:3)));
        signal=harmonics*(.28+.72*std::exp(-t*(preset?2.4:1.1)));
    }
    return int(4300*velocity/127.*signal*std::min(1.,double(age)/48.));
}
void MidiLayer::silence() {for(auto& gate:gates) gate.store(0);}
void MidiLayer::prepare(Instrument instrument,unsigned sound) {
    kind=instrument;preset=sound;silence();voices={};loopCursor=0;pattern({});
}
void MidiLayer::gate(unsigned pitch,unsigned velocity,bool retrigger) {
    auto old=gates.at(pitch).load();
    unsigned generation=(old>>8)+(retrigger?1u:0u);
    gates[pitch].store((generation<<8)|velocity);
}
void MidiLayer::pattern(std::vector<int16_t> pcm) {
    std::atomic_store(&loop,std::make_shared<const std::vector<int16_t>>(std::move(pcm)));
}
void MidiLayer::render(int16_t* output,unsigned frames) {
    auto pattern=std::atomic_load(&loop);
    if(pattern && !pattern->empty()) {
        for(unsigned i=0;i<frames*channels;++i) {
            output[i]=int16_t(std::clamp(int(output[i])+(*pattern)[loopCursor%pattern->size()],-32768,32767));
            ++loopCursor;
        }
    }
    for(unsigned k=0;k<128;++k) {
        unsigned state=gates[k].load(),velocity=state&255;
        auto& v=voices[k];
        if(!velocity){v.age=0;continue;}
        if((state>>8)!=v.serial){v.serial=state>>8;v.age=0;}
        for(unsigned i=0;i<frames;++i,++v.age) {
            if(v.age>=voiceDuration(kind,k,maxFrames)) continue;
            int sample=midiSample(kind,preset,k,velocity,v.age);
            for(unsigned ch=0;ch<channels;++ch) {
                auto& out=output[i*channels+ch];out=int16_t(std::clamp(int(out)+sample,-32768,32767));
            }
        }
    }
}
}

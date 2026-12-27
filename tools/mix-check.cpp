#include "mix.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace studio;
namespace fs=std::filesystem;
constexpr unsigned span=4*barFrames;
void checkThat(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
std::vector<int16_t> guitar(bool lead) {
    unsigned n=lead?3*barFrames:span;
    std::vector<int16_t> pcm(2*n);
    constexpr unsigned step=rate/4;
    const int roots[]={45,41,48,43},melody[]={12,19,17,15,12,10,7,10};
    constexpr double tau=6.283185307179586;
    for(unsigned i=0;i<n;++i){
        unsigned pick=i/step,bar=(pick/8+(lead?1:0))%4;
        double t=double(i%step)/rate;
        double env=std::min(1.,t*350)*std::exp(-t*(lead?9:13))*std::min(1.,(step-i%step)/120.);
        auto string=[&](int fret){
            double phase=tau*440*std::pow(2.,(roots[bar]+fret-69)/12.)*t;
            return std::sin(phase)+.38*std::sin(2*phase)+.17*std::sin(3*phase)+.08*std::sin(5*phase);
        };
        double signal=lead?string(melody[pick%8]):(string(0)+.68*string(7));
        pcm[2*i]=pcm[2*i+1]=int16_t(std::round(signal*env*(lead?5900:4300)));
    }
    return pcm;
}
Project demo(const Path& dir) {
    fs::create_directories(dir/L"Band");
    auto p=Project::create(dir/L"work");
    for(unsigned i=0;i<2;++i){
        if(i)p.add();
        p.cursor=i*barFrames;
        p.tracks[i].name=i?L"Lead guitar":L"Rhythm guitar";
        auto id=uuid();auto pcm=guitar(i!=0);writeWave(p.media(id),pcm);
        p.placeTake(i,id,0,unsigned(pcm.size()/2));
        Channel c;c.db=i?-3:-4;c.pan=i?72:-72;
        if(i)c.fx={defaultSlot(Effect::EQ),defaultSlot(Effect::Compressor),defaultSlot(Effect::Delay)};
        p.setChannel(c);
    }
    unsigned roots[]={45,41,48,43};
    for(auto kind:{Instrument::Bass,Instrument::Drums}){
        p.cursor=0;p.add(kind);
        std::vector<Note> notes;
        for(unsigned i=0;i<16;++i){
            unsigned at=i*rate/2;
            if(kind==Instrument::Bass)notes.push_back({at,rate/3,roots[i/4]-12,86});
            else{
                notes.push_back({at,rate/5,i%2?38u:36u,93,9});
                notes.push_back({at+rate/4,rate/8,42,64,9});
            }
        }
        p.midiTake(0,span,notes,false);Channel c;c.db=kind==Instrument::Bass?-9:-6;p.setChannel(c);
    }
    p.selected=1;p.clipId=p.tracks[1].clips.front().id;p.cursor=0;p.rangeEnd=2*barFrames;
    auto c=p.tracks[1].channel;c.fx.back().amount[1]=55;c.fx.back().bankB=true;
    p.setChannel(c);p.saveAs(dir/L"Band"/L"Band.maxstudio");return p;
}
unsigned header(const std::vector<unsigned char>& data,int offset,int size){
    unsigned v=0;for(int i=0;i<size;++i)v|=unsigned(data.at(offset+i))<<(8*i);return v;
}
std::vector<int32_t> readPCM(const Path& path,unsigned hz,unsigned bits,unsigned frames) {
    std::ifstream in(path,std::ios::binary);
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in),{}};
    checkThat(bytes.size()==44+uint64_t(frames)*2*bits/8 && header(bytes,20,2)==1 && header(bytes,22,2)==2 &&
              header(bytes,24,4)==hz && header(bytes,34,2)==bits && header(bytes,40,4)==bytes.size()-44,"PCM header mismatch");
    unsigned width=bits/8;
    std::vector<int32_t> samples(frames*2);
    for(unsigned i=0;i<samples.size();++i){
        auto n=int(header(bytes,44+i*width,width));samples[i]=n>=(1<<(bits-1))?n-(1<<bits):n;
    }
    return samples;
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc<2)return 1;
        Path dir=Path(argv[1]);if(argc==2)dir/=uuid();
        auto p=demo(dir);auto path=p.manifest;auto selected=p.clipId;auto original=p.mix();
        auto source=p.media(p.tracks[1].clips[0].source);auto raw=Session::readTake(source);
        p.lock.reset();p=Project::open(path);
        checkThat(p.selected==1 && p.clipId==selected && p.mix()==original,"Reopen changed playback or selection");
        p.undo();checkThat(p.mix()!=original && !p.tracks[1].channel.fx.back().bankB,"Persistent mixer Undo failed");
        p.undo(true);checkThat(p.mix()==original,"Redo mismatch");
        auto c=p.tracks[1].channel;c.fx[2].bypass=true;p.setChannel(c);
        checkThat(p.mix()!=original && p.tracks[1].channel.fx[2].bankB,"Bypass changed bank or failed");
        p.undo();c=p.tracks[1].channel;std::swap(c.fx[1],c.fx[2]);p.setChannel(c);
        checkThat(p.mix()!=original && p.tracks[1].channel.fx[1].bankB,"Reorder lost bank or no audible change");
        p.undo();checkThat(p.mix()==original && Session::readTake(source)==raw,"Undo or source integrity failed");
        p.cursor=rate/2;p.rangeEnd=rate*3;
        unsigned cases=0,maxSum=0,maxPlayback=0;
        for(unsigned hz:{rate,48000u})for(unsigned bits:{16u,24u})for(bool selectedRange:{false,true}){
            ExportSettings cfg{hz,bits,false,selectedRange};
            auto name=std::to_wstring(hz)+L"-"+std::to_wstring(bits)+(selectedRange?L"-range":L"-full");
            auto wav=dir/(name+L".wav");exportAudio(p,wav,cfg);
            unsigned length=selectedRange?p.rangeEnd-p.cursor:p.duration();
            unsigned frames=unsigned((uint64_t(length)*hz+rate/2)/rate);
            auto mix=readPCM(wav,hz,bits,frames);
            if(hz==rate && bits==16){
                unsigned first=selectedRange?p.cursor:0;
                Mixer device(p,first,first+length);
                std::array<int16_t,386> callback{};
                for(unsigned pos=0;pos<frames;pos+=193){
                    unsigned n=std::min(193u,frames-pos);device.render(callback.data(),n);
                    for(unsigned j=0;j<2*n;++j)maxPlayback=std::max(maxPlayback,unsigned(std::abs(callback[j]-mix[2*pos+j])));
                }
                for(size_t i=0;i<mix.size();++i)checkThat(mix[i]==original[first*2+i],"Export seek history mismatch");
            }
            auto folder=dir/name;cfg.stems=true;exportAudio(p,folder,cfg);
            std::vector<int> sum(mix.size());unsigned files=0;
            for(auto& entry:fs::directory_iterator(folder)){
                auto pcm=readPCM(entry.path(),hz,bits,frames);++files;
                for(size_t i=0;i<pcm.size();++i)sum[i]+=pcm[i];
            }
            checkThat(files==4,"Missing stem");
            for(size_t i=0;i<mix.size();++i)maxSum=std::max(maxSum,unsigned(std::abs(sum[i]-mix[i])));
            cases+=2;
        }
        checkThat(maxPlayback==0 && maxSum<=2,"Mix vs playback/stems mismatch");
        c=p.tracks[1].channel;c.solo=true;p.setChannel(c);
        auto solo=p.mix();
        checkThat(solo!=original && std::any_of(solo.begin(),solo.end(),[](int x){return x!=0;}),"Solo failed");
        c.mute=true;p.setChannel(c);auto muted=p.mix();
        checkThat(std::all_of(muted.begin(),muted.end(),[](int x){return !x;}),"Mute did not override Solo");
        auto silentDir=dir/L"mute-solo-stems";
        exportAudio(p,silentDir,{rate,16,true,false});
        for(const auto& entry:fs::directory_iterator(silentDir)){
            auto pcm=Session::readTake(entry.path());
            checkThat(std::all_of(pcm.begin(),pcm.end(),[](int x){return x==0;}),"Muted stem contained audio");
        }
        p.undo();p.undo();
        auto protectedWav=dir/L"44100-16-full.wav";
        bool cancelled=false;
        try {exportAudio(p,protectedWav,{},[](unsigned,unsigned){return false;});}
        catch(const std::runtime_error&){cancelled=true;}
        checkThat(cancelled,"Export did not cancel");
        checkThat(Session::readTake(protectedWav)==original,"Cancellation damaged existing WAV");
        p.cursor=0;p.rangeEnd=2*barFrames;p.save();
        std::cout<<"format_mode_range_cases="<<cases<<" stems_per_set=4 full_frames_44100="<<span
                 <<" max_device_vs_pcm16_lsb="<<maxPlayback<<" max_stem_sum_error_lsb="<<maxSum
                 <<" reopen_undo_redo=pass source_unchanged=pass mute_solo=pass cancel=pass\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}

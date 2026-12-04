#include "mix.hpp"
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace studio {
namespace fs=std::filesystem;
namespace {
void word(std::ostream& stream,unsigned value,unsigned bytes) {
    while(bytes--){stream.put(char(value&255));value>>=8;}
}
void encode(const Project& p,const Path& file,unsigned first,unsigned end,int stem,
            const ExportSettings& cfg,const Progress& progress,unsigned offset,unsigned total) {
    Mixer mixer(p,first,end,-1,stem);
    std::ofstream out(file,std::ios::binary);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    unsigned frames=unsigned((uint64_t(end-first)*cfg.hz+rate/2)/rate);
    unsigned width=cfg.bits/8,bytes=frames*2*width;
    out.write("RIFF",4);word(out,36+bytes,4);out.write("WAVEfmt ",8);
    word(out,16,4);word(out,1,2);word(out,2,2);word(out,cfg.hz,4);word(out,cfg.hz*2*width,4);
    word(out,width*2,2);word(out,cfg.bits,2);out.write("data",4);word(out,bytes,4);
    constexpr unsigned batch=2048;
    std::array<float,batch*2> input{};
    unsigned used=0,available=0;
    auto sample=[&](std::array<float,2>& pair){
        if(used==available){available=mixer.block(input.data(),batch);used=0;}
        if(available){pair={input[2*used],input[2*used+1]};++used;}
    };
    std::array<float,2> left{},right{};
    sample(left);right=left;sample(right);
    unsigned index=0;int scale=1<<(cfg.bits-16),limit=32768*scale;
    std::array<char,batch*6> encoded{};
    for(unsigned base=0;base<frames;base+=batch){
        unsigned count=std::min(batch,frames-base);
        if(progress && !progress(offset+unsigned(uint64_t(base)*rate/cfg.hz),total))
            throw std::runtime_error("Export cancelled");
        auto dst=encoded.begin();
        for(unsigned i=0;i<count;++i){
            uint64_t position=uint64_t(base+i)*rate;
            unsigned target=unsigned(position/cfg.hz);
            while(index<target){left=right;sample(right);++index;}
            double fraction=double(position%cfg.hz)/cfg.hz;
            for(unsigned ch=0;ch<2;++ch){
                double value=scale*(left[ch]+fraction*(double(right[ch])-left[ch]));
                auto pcm=unsigned(int(std::round(std::clamp(value,-double(limit),double(limit-1)))));
                for(unsigned b=0;b<width;++b){*dst++=char(pcm&255);pcm>>=8;}
            }
        }
        out.write(encoded.data(),count*2*width);
    }
    out.close();
}
}
void exportAudio(const Project& p,const Path& dest,const ExportSettings& cfg,const Progress& progress) {
    if((cfg.hz!=rate && cfg.hz!=48000) || (cfg.bits!=16 && cfg.bits!=24))throw std::runtime_error("Unsupported PCM format");
    unsigned first=cfg.selection?p.cursor:0,end=cfg.selection?p.rangeEnd:p.duration();
    if(end<=first || end>maxFrames)throw std::runtime_error("Choose an export range");
    if(cfg.stems && fs::exists(dest))throw std::runtime_error("Stems folder already exists");
    if(!cfg.stems) {
        if(_wcsicmp(dest.extension().c_str(),L".wav")!=0)throw std::runtime_error("Choose a WAV filename");
        if(fs::exists(dest))for(auto& entry:fs::directory_iterator(p.manifest.parent_path())) {
            GUID id{};
            if(SUCCEEDED(CLSIDFromString((L"{"+entry.path().stem().wstring()+L"}").c_str(),&id)) &&
               fs::equivalent(dest,entry.path()))throw std::runtime_error("Original source is protected");
        }
    }
    Path tmp=dest.parent_path()/(uuid()+L".tmp");
    unsigned count=cfg.stems?unsigned(p.tracks.size()):1,total=(end-first)*count;
    try {
        if(cfg.stems && !fs::create_directory(tmp))throw std::runtime_error("Cannot create stems folder");
        for(unsigned i=0;i<count;++i) {
            // Stable filenames also handle duplicate track names and reserved Windows names.
            Path file=cfg.stems?tmp/(std::to_wstring(i+1)+L"-"+p.tracks[i].id+L".wav"):tmp;
            encode(p,file,first,end,cfg.stems?int(i):-1,cfg,progress,i*(end-first),total);
        }
        if(progress && !progress(total,total))throw std::runtime_error("Export cancelled");
        if(!MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH|(cfg.stems?0:MOVEFILE_REPLACE_EXISTING)))
            throw std::runtime_error("Cannot publish exported files");
    } catch(...) {std::error_code ec;fs::remove_all(tmp,ec);throw;}
}
}

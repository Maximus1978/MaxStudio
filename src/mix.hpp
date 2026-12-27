#pragma once
#include "project.hpp"
namespace studio {
void validate(const Channel& channel);
std::pair<int,int> limits(Effect type);
Slot defaultSlot(Effect type);

// Source buffers are decoded before transport starts. The same block renderer feeds
// the device and the file encoder, including filter history before a range.
class Mixer final : public AudioLayer {
    struct Impl;
    std::unique_ptr<Impl> engine;
public:
    Mixer(const Project& project,unsigned first,unsigned end,int exclude=-1,int only=-1);
    ~Mixer();
    void channel(size_t index,const Channel& settings);
    unsigned block(float* output,unsigned frames);
    void render(int16_t* output,unsigned frames) override;
    bool ended() const;
};
struct ExportSettings {
    unsigned hz=rate, bits=16;
    bool stems=false, selection=false;
};
using Progress=std::function<bool(unsigned,unsigned)>;
void exportAudio(const Project&,const Path&,const ExportSettings&,const Progress& progress={});
}

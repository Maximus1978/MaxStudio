#include "project.hpp"
using namespace studio;
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 1;
    auto p=Project::open(argv[1]);
    if(p.time.bpm!=90 || p.time.bar()!=117600)return 2;
    p.cursor=p.time.bar();
    auto backing=p.mix(-1,p.cursor);
    Session out;out.beginBeatAt(p.cursor,p.time);
    out.preparePerformance(std::move(backing));
    std::vector<int16_t> pcm((Session::primeFrames+p.time.bar()+p.time.beat())*channels);
    out.render(pcm.data(),unsigned(pcm.size()/channels));
    pcm.erase(pcm.begin(),pcm.begin()+Session::primeFrames*channels);
    writeWave(argv[2],pcm);
}
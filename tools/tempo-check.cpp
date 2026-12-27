#include "project.hpp"
#include <iostream>
#include <stdexcept>
using namespace studio;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void performance(MusicalTime t){
    Session device;
    device.beginBeatAt(t.bar(),t);
    device.preparePerformance(std::vector<int16_t>(t.bar()*channels,123));
    unsigned lead=t.bar(),prime=Session::primeFrames;
    std::vector<int16_t> stream((prime+2*lead)*channels,-1);
    // Force callbacks to straddle the downbeat.
    for(unsigned i=0;i<prime+2*lead;i+=317)device.render(stream.data()+i*channels,std::min(317u,prime+2*lead-i));
    auto pcm=stream.data()+prime*channels;
    check(std::all_of(stream.data(),pcm,[](auto x){return x==0;}),"Non-silent stream start");
    unsigned starts=0;
    for(unsigned i=0;i<lead;i++){
        unsigned beat=t.beatAt(i),phase=i-t.beat(beat);
        check((pcm[2*i]!=0)==(phase<220) && pcm[2*i]==pcm[2*i+1],"Extra or missing count-in sound");
        if(!phase){
            ++starts;
            check(pcm[2*i]==(beat?2640:4840),"Incorrect accent");
        }
        check(pcm[(lead+i)*2]==123,"Backing out of sync or leaked click");
    }
    check(starts==t.numerator && t.beatAt(lead)==starts && lead==t.step(t.steps()),"Meter mismatch");
    device.beginBeatAt(lead,t);device.enableClick(true);device.preparePerformance({});
    device.render(stream.data(),prime+lead*2);
    for(unsigned i=lead;i<2*lead;++i)
        check((pcm[i*2]!=0)==(i-t.beat(t.beatAt(i))<220),"Metronome disagrees with timeline");
}
int wmain(int argc,wchar_t** argv){
    try{
        for(auto t:{MusicalTime{},MusicalTime{90},MusicalTime{137},MusicalTime{90,3,4},MusicalTime{40},MusicalTime{240}})
            performance(t);
        check(MusicalTime{90,3,4}.bar()==88200 && MusicalTime{90}.bar()==117600,"Wrong bar duration");
        if(argc!=2)return 1;
        auto dir=Path(argv[1])/uuid();std::filesystem::create_directories(dir);
        auto file=dir/L"Tempo.maxstudio";
        std::vector<int16_t> before;
        {
            auto p=Project::create(dir/L"draft");p.saveAs(file);
            check(p.time.bpm==120,"Wrong default");
            p.setTempo(90);p.setTempo(120);p.cursor=p.time.bar();
            p.add(Instrument::Drums);
            auto id=p.clipId;
            p.setNotes({{p.time.step(1),p.time.step(3)-p.time.step(1),36,100,9},{p.time.beat(2),p.time.beat(),38,96,9}});
            p.setTempo(137);p.setTempo(90);
            const auto& c=*p.selectedClip();
            check(p.clipId==id && c.start==117600 && c.length==117600 && p.cursor==117600,"Clip moved");
            check(c.notes[0].start==7350 && c.notes[0].length==14700 &&
                  c.notes[1].start==58800 && c.notes[1].length==29400,"Notes moved");
            p.undo();check(p.time.bpm==137,"Undo tempo");p.undo(true);
            before=p.mix();check(before.size()==235200*channels,"Unexpected export length");
            auto first=before.begin()+124950*channels;
            check(std::all_of(before.begin(),first,[](auto v){return !v;}) &&
                  std::any_of(first,first+1000,[](auto v){return v!=0;}),"Count-in in mix or wrong drum onset");
            p.save();
        }
        auto q=Project::open(file);
        check(q.time.bpm==90 && q.mix()==before,"Tempo or render lost on reopen");
        q.add();auto source=uuid();writeWave(q.media(source),std::vector<int16_t>(130000*channels,11));
        q.placeTake(q.selected,source,117600,130000);
        bool locked=false;
        try{q.setTempo(120);}catch(const std::runtime_error&){locked=true;}
        check(locked && q.time.bpm==90 && q.selectedClip()->start==117600 && q.selectedClip()->length==12400,"Audio moved");
        std::cout<<"Tempo, meter, count-in, backing and render OK\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

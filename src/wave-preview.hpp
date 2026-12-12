#pragma once
#include "audio.hpp"
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
namespace studio {
// One envelope value per 512 project-rate frames. Immutable after publication.
struct Envelope {
    unsigned frames=0;
    std::vector<int> peaks;
    int atFrame(int64_t frame,unsigned width) const {
        if(frame<0 || size_t(frame/512)>=peaks.size())return 0;
        size_t i=size_t(frame/512),end=std::min(peaks.size(),size_t(frame+width)/512+1);
        return *std::max_element(peaks.begin()+i,peaks.begin()+end);
    }
};
class WavePreview {
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Path> pending;
    std::map<Path,std::shared_ptr<Envelope>> cache;
    std::atomic<bool> stopping{false};
    std::thread worker;
    void run(){
        for(;;){
            Path path;
            {std::unique_lock<std::mutex> l(mutex);ready.wait(l,[&]{return stopping || !pending.empty();});
             if(stopping)return;path=std::move(pending.front());pending.pop_front();}
            auto envelope=std::make_shared<Envelope>();
            ma_decoder decoder{};auto config=ma_decoder_config_init(ma_format_s16,channels,rate);
            if(ma_decoder_init_file_w(path.c_str(),&config,&decoder)==MA_SUCCESS){
                int16_t pcm[512*channels];
                while(!stopping && envelope->peaks.size()<=maxFrames/512){
                    ma_uint64 n=0;auto result=ma_decoder_read_pcm_frames(&decoder,pcm,512,&n);
                    if(!n)break;
                    envelope->frames+=unsigned(n);
                    int value=0;for(unsigned i=0;i<n*channels;++i)value=std::max(value,std::abs(int(pcm[i])));
                    envelope->peaks.push_back(value);if(result!=MA_SUCCESS)break;
                }
                ma_decoder_uninit(&decoder);
            }
            std::lock_guard<std::mutex> l(mutex);cache[path]=std::move(envelope);
        }
    }
public:
    WavePreview():worker([this]{run();}){}
    ~WavePreview(){{std::lock_guard<std::mutex> l(mutex);stopping=true;}ready.notify_one();worker.join();}
    std::shared_ptr<const Envelope> get(const Path& path){
        std::lock_guard<std::mutex> l(mutex);auto [i,added]=cache.try_emplace(path);
        if(added){pending.push_back(path);ready.notify_one();}return i->second;
    }
};
}

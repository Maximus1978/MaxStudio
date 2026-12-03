#pragma once
#include "audio.hpp"
#include <memory>

namespace studio {
std::wstring uuid();
struct Track {
    std::wstring id, name, input, source;
    unsigned skip = 0;
};
struct Project {
    Path manifest;
    std::wstring id;
    std::vector<Track> tracks;
    std::shared_ptr<void> lock;
    static Project create(const Path& parent);
    static Project open(const Path& file);
    void save() const;
    void saveAs(const Path& file);
    void stageTake(size_t index, const std::wstring& source,unsigned skip) const;
    void commitTake();
    Path finishTake(Session& session,size_t index,const std::wstring& source,unsigned skip);
    Path pending() const { auto p=manifest; p+=L".pending"; return p; }
    void add();
    std::vector<int16_t> mix(int exclude = -1) const;
    void exportMix(const Path& path) const;
};
bool recoverWave(const Path& destination);
void writeWave(const Path& path, const std::vector<int16_t>& pcm);
}

#pragma once
#include "project.hpp"
#include "midi-input.hpp"

namespace studio {
std::optional<std::wstring> renameTrack(HWND owner,const std::wstring& name);
struct TrackSetup {
    Instrument kind=Instrument::Audio;
    std::wstring name, input, port;
    unsigned sound=0;
};
std::optional<TrackSetup> chooseTrack(HWND owner, Instrument kind,
    const std::wstring& suggestedName, const std::wstring& lastInput);
}

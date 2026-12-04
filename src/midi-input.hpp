#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <mmddk.h>
#include <vector>
#include <string>
#include <stdexcept>

namespace studio {
struct MidiPort {UINT index;std::wstring key,name;};
inline std::vector<MidiPort> midiPorts() {
    std::vector<MidiPort> ports;
    for(UINT i=0;i<midiInGetNumDevs();++i) {
        MIDIINCAPSW caps{};
        if(midiInGetDevCapsW(i,&caps,sizeof(caps))!=MMSYSERR_NOERROR)continue;
        DWORD size=0;auto dev=reinterpret_cast<HMIDIIN>(UINT_PTR(i));
        std::wstring key;
        if(!midiInMessage(dev,DRV_QUERYDEVICEINTERFACESIZE,reinterpret_cast<DWORD_PTR>(&size),0) && size>=2 && size<65536) {
            std::vector<wchar_t> buf(size/2+1);
            if(!midiInMessage(dev,DRV_QUERYDEVICEINTERFACE,reinterpret_cast<DWORD_PTR>(buf.data()),size))key=buf.data();
        }
        if(key.empty())key=std::wstring(caps.szPname)+L"/"+std::to_wstring(caps.wMid)+L"/"+std::to_wstring(caps.wPid);
        auto base=key;unsigned suffix=1;
        while(std::any_of(ports.begin(),ports.end(),[&](auto& p){return p.key==key;}))key=base+L"#"+std::to_wstring(++suffix);
        ports.push_back({i,key,caps.szPname});
    }
    return ports;
}
class MidiInput {
    HMIDIIN device{};
    HWND window{};
    static void CALLBACK input(HMIDIIN,UINT msg,DWORD_PTR self,DWORD_PTR data,DWORD_PTR time) {
        auto& port=*reinterpret_cast<MidiInput*>(self);
        if(msg==MIM_DATA || msg==MIM_MOREDATA)PostMessageW(port.window,packet,WPARAM(data),LPARAM(time));
        if(msg==MIM_ERROR || msg==MIM_CLOSE)PostMessageW(port.window,lost,0,0);
    }
public:
    static constexpr UINT packet=WM_APP+24,lost=WM_APP+25;
    void open(HWND owner,UINT index) {
        close();window=owner;
        if(midiInOpen(&device,index,reinterpret_cast<DWORD_PTR>(input),reinterpret_cast<DWORD_PTR>(this),CALLBACK_FUNCTION|MIDI_IO_STATUS))
            throw std::runtime_error("Cannot open MIDI input");
        if(midiInStart(device)){close();throw std::runtime_error("Cannot start MIDI input");}
    }
    template<class Receiver> void stop(Receiver receive) {
        if(!device)return;
        midiInStop(device);midiInReset(device);midiInClose(device);device=nullptr;
        MSG msg;
        while(PeekMessageW(&msg,window,packet,lost,PM_REMOVE))
            if(msg.message==packet)receive(unsigned(msg.wParam),DWORD(msg.lParam));
    }
    void close(){stop([](unsigned,DWORD){});}
    ~MidiInput(){close();}
};
}

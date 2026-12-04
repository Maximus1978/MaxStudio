#include <algorithm>
#include "export-dialog.hpp"
#include "midi-input.hpp"
#include <commdlg.h>
#include "controls.h"
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cmath>

#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace {
using namespace studio;
constexpr wchar_t prefs[] = L"Software\\MaxStudio\\Recorder";
std::wstring preference(const wchar_t* name) {
    wchar_t value[1024]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, prefs, name, RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS) return value;
    return {};
}
void remember(const wchar_t* name, const std::wstring& value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, prefs, name, REG_SZ, value.c_str(), static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)));
}
Path dataFolder() {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) throw std::runtime_error("LocalAppData unavailable");
    Path path = Path(local) / L"MaxStudio";
    CoTaskMemFree(local);
    return path;
}
class StudioWindow {
    HWND window{};
    MidiLayer layer;
    std::unique_ptr<Mixer> liveMix;
    bool mixerVisible=false;
    size_t fxIndex=0;
    ExportSettings exportSettings;
    Session audio;
    MidiInput midiIn;
    MidiPass pass;
    std::vector<MidiPort> ports;
    bool midiArmed=false,midiRecording=false,replacing=false,looping=false;
    std::wstring editorId;
    unsigned gridPage=0,basePitch=60,dragStep=0,midiLimit=0,lastEvent=0;
    ULONGLONG portChecked=0;
    int dragNote=-1,mousePitch=-1;
    std::array<int,256> pcDown{};
    Path root=dataFolder(), projects=root/L"Projects", last;
    Project project;
    Path initial;

    std::wstring pendingId;
    unsigned skip=0;
    Track& track() { return project.tracks.at(project.selected); }
    bool hasMusic() const {
        return std::any_of(project.tracks.begin(),project.tracks.end(),[](const Track& t){return !t.clips.empty();});
    }
    Path choose(bool save,bool wav,bool midi=false) {
        wchar_t buffer[32768]{};
        OPENFILENAMEW picker{sizeof(picker)};
        picker.hwndOwner=window; picker.lpstrFile=buffer; picker.nMaxFile=32768;
        picker.lpstrFilter=midi?L"MIDI\0*.mid;*.midi\0":wav?L"Stereo WAV\0*.wav\0":L"MaxStudio project\0*.maxstudio\0";
        picker.lpstrDefExt=midi?L"mid":wav?L"wav":L"maxstudio";
        auto folder=project.manifest.parent_path().wstring();
        picker.lpstrInitialDir=folder.c_str();
        picker.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        return (save?GetSaveFileNameW(&picker):GetOpenFileNameW(&picker))?Path(buffer):Path{};
    }
    void listTracks() {
        SendDlgItemMessageW(window,ID_TRACK,CB_RESETCONTENT,0,0);
        for (auto& t:project.tracks) {
            auto label=t.name+(t.clips.empty()?L"":t.kind==Instrument::Audio?L"  • WAV":L"  • MIDI");
            SendDlgItemMessageW(window,ID_TRACK,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendDlgItemMessageW(window,ID_TRACK,CB_SETCURSEL,project.selected,0);
    }
    void showTrack() {
        audio.disarm();setupMidiTrack();
        listTracks();
        auto name=track().name;
        SetDlgItemTextW(window,ID_NAME,name.c_str());
        fill(ID_INPUT,inputs,track().input.empty()?preference(L"Input"):track().input);
        syncTimeline();
    }
    std::vector<Endpoint> inputs, outputs;
    ULONGLONG started = 0, tail = 0;
    void say(const std::wstring& msg) {
        SetDlgItemTextW(window, ID_STATUS, msg.c_str());
        std::ofstream log(root / L"session.log", std::ios::app | std::ios::binary);
        const int n = WideCharToMultiByte(CP_UTF8, 0, msg.data(), static_cast<int>(msg.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(n, 0);
        WideCharToMultiByte(CP_UTF8, 0, msg.data(), static_cast<int>(msg.size()), utf8.data(), n, nullptr, nullptr);
        SYSTEMTIME t{}; GetSystemTime(&t);
        log << t.wYear << "-" << t.wMonth << "-" << t.wDay << " " << t.wHour << ":" << t.wMinute << ":" << t.wSecond << " UTC " << utf8 << "\n";
    }
    int selection(int id) const { return static_cast<int>(SendDlgItemMessageW(window, id, CB_GETCURSEL, 0, 0)); }
    void fill(int id, const std::vector<Endpoint>& items, const std::wstring& saved) {
        SendDlgItemMessageW(window, id, CB_RESETCONTENT, 0, 0);
        int choice = -1;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            SendDlgItemMessageW(window, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(items[i].name.c_str()));
            if (saved == items[i].key() || (saved.empty() && items[i].preferred)) choice = i;
        }
        if (saved.empty() && choice < 0 && !items.empty()) choice = 0;
        SendDlgItemMessageW(window, id, CB_SETCURSEL, choice, 0);
    }
    void refresh() {
        auto currentOut = selection(ID_OUTPUT);
        auto currentIn = selection(ID_INPUT);
        auto inputKey = currentIn >= 0 ? inputs.at(currentIn).key() : preference(L"Input");
        auto outputKey = currentOut >= 0 ? outputs.at(currentOut).key() : preference(L"Output");
        audio.disarm();
        audio.devices(inputs, outputs);
        if (!project.tracks.empty() && !instrument() && !track().input.empty()) inputKey=track().input;
        fill(ID_INPUT, inputs, inputKey); fill(ID_OUTPUT, outputs, outputKey);
        if (inputs.empty()) say(L"Входы не найдены. Подключите микрофон или Spark по USB и обновите устройства.");
        else if (selection(ID_INPUT) < 0) say(L"Прежний вход недоступен. Выберите доступный вход и нажмите «Подготовить».");
        else say(L"Выберите вход и нажмите «Подготовить», чтобы увидеть уровень.");
    }
    unsigned pageStart=0, pageBars=8;
    int dragX=-1, previewX=-1;
    unsigned dragFrame=0, oldStart=0;
    Edit dragEdit=Edit::Move;
    bool updating=false;
    static constexpr int gutter=58, ruler=22;
    bool busy() const { return audio.recording() || audio.playing(); }
    unsigned snapped(unsigned frame) const {
        if(!IsDlgButtonChecked(window,ID_SNAP)) return frame;
        constexpr unsigned beat=barFrames/4;
        return std::min(maxFrames,((frame+beat/2)/beat)*beat);
    }
    int xAt(unsigned frame,int width) const {
        return gutter+int((int64_t(frame)-pageStart)*(width-gutter)/(pageBars*barFrames));
    }
    unsigned atX(int x,int width) const {
        return unsigned(std::clamp<int64_t>(pageStart+int64_t(x-gutter)*pageBars*barFrames/std::max(1,width-gutter),0,maxFrames));
    }
    void reveal(unsigned frame) {
        if(frame<pageStart || frame>=pageStart+pageBars*barFrames)
            pageStart=std::min(maxFrames-pageBars*barFrames,frame/barFrames*barFrames);
    }
    void syncTimeline() {
        updating=true;
        SetDlgItemInt(window,ID_CURSOR,project.cursor,FALSE);
        updating=false;
        auto range=project.rangeEnd>project.cursor?L"До кадра "+std::to_wstring(project.rangeEnd):L"До нажатия «Стоп»";
        SetDlgItemTextW(window,ID_RANGE,range.c_str());
        auto combo=GetDlgItem(window,ID_CLIPS);
        SendMessageW(combo,CB_RESETCONTENT,0,0);
        for(auto& c:track().clips) {
            auto label=L"Такт "+std::to_wstring(1+c.start/barFrames)+L" · кадр "+std::to_wstring(c.start)+L" · "+c.id.substr(0,6);
            auto index=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            if(c.id==project.clipId) SendMessageW(combo,CB_SETCURSEL,index,0);
        }
        const Clip* c=project.selectedClip();
        last=c && !instrument()?project.media(c->source):Path{};
        SetDlgItemTextW(window,ID_PATH,(last.empty()?project.manifest:last).c_str());
        if(c && c->captureSkip>=Session::leadFrames)
            SetDlgItemInt(window,ID_LATENCY,((c->captureSkip-Session::leadFrames)*1000+rate/2)/rate,FALSE);
        std::wstring info=c?L"Клип "+c->id.substr(0,8)+L" · ["+std::to_wstring(c->start)+L", "+std::to_wstring(c->end())+
            L")\nНачало в исходнике "+std::to_wstring(c->offset)+L" · длина "+std::to_wstring(c->length)+L" кадров"
            :L"Щёлкните по клипу для выбора или по линейке для установки курсора.";
        SetDlgItemTextW(window,ID_INFO,info.c_str());
        midiLayout();InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
    }
    void setCursor(unsigned pos) {
        project.cursor=pos;
        if(project.rangeEnd<=pos) project.rangeEnd=0;
        reveal(pos);syncTimeline();
    }
    void paintTimeline(HWND h) {
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
        auto font=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0)));
        SetBkMode(dc,TRANSPARENT);
        auto fill=[&](RECT area,COLORREF color){auto brush=CreateSolidBrush(color);FillRect(dc,&area,brush);DeleteObject(brush);};
        fill(r,RGB(244,246,249));
        int row=std::max(1,(int(r.bottom)-ruler)/int(std::max<size_t>(2,project.tracks.size())));
        if(project.rangeEnd>project.cursor)
            fill({std::max(gutter,xAt(project.cursor,r.right)),0,xAt(project.rangeEnd,r.right),r.bottom},RGB(222,239,235));
        for(unsigned b=0;b<=pageBars;++b) {
            auto frame=pageStart+b*barFrames;int x=xAt(frame,r.right);
            fill({x,0,x+1,r.bottom},RGB(167,178,189));
            if(pageBars<=16 || b%(pageBars/16)==0) {
                auto text=std::to_wstring(frame/barFrames+1);
                TextOutW(dc,x+3,2,text.c_str(),int(text.size()));
            }
            if(pageBars<=8) for(unsigned beat=1;beat<4;++beat) {
                int bx=xAt(frame+beat*barFrames/4,r.right);
                fill({bx,ruler,bx+1,r.bottom},RGB(222,226,231));
            }
        }
        for(size_t i=0;i<project.tracks.size();++i) {
            int top=ruler+int(i)*row;
            fill({0,top,gutter,top+row},i==project.selected?RGB(202,220,237):RGB(229,234,239));
            RECT label={2,top+2,gutter-1,top+row};auto& t=project.tracks[i];
            SetTextColor(dc,RGB(28,45,66));
            auto caption=(t.channel.mute?std::wstring(L"M "):L"")+(t.channel.solo?L"S ":L"")+t.name;
            DrawTextW(dc,caption.c_str(),-1,&label,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
            for(auto& c:t.clips) {
                if(c.end()<=pageStart || c.start>=pageStart+pageBars*barFrames) continue;
                RECT box={std::max(gutter,xAt(c.start,r.right)),top+3,std::min<int>(r.right,std::max(xAt(c.start,r.right)+1,xAt(c.end(),r.right))),top+row-3};
                fill(box,c.id==project.clipId?RGB(30,96,149):i?RGB(73,117,103):RGB(82,108,138));
                FrameRect(dc,&box,GetSysColorBrush(COLOR_WINDOW));
                box.left+=4;SetTextColor(dc,RGB(255,255,255));
                auto text=c.id.substr(0,6);
                DrawTextW(dc,text.c_str(),-1,&box,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            }
        }
        unsigned head=project.cursor;
        if(busy()) {
            auto elapsed=GetTickCount64()-started;
            auto countIn=audio.recording()?1500u:0u;
            if(elapsed>countIn) head+=unsigned(std::min<ULONGLONG>(maxFrames-head,(elapsed-countIn)*rate/1000));
        }
        auto x=xAt(head,r.right);
        if(x>=gutter) fill({x,0,x+2,r.bottom},RGB(177,68,25));
        if(dragX>=0 && previewX>=gutter) fill({previewX,0,previewX+2,r.bottom},RGB(18,48,78));
        SelectObject(dc,font);EndPaint(h,&ps);
    }
    static LRESULT CALLBACK timelineProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto& app=*reinterpret_cast<StudioWindow*>(data);
        try {
            if(msg==WM_PAINT){app.paintTimeline(h);return 0;}
            if(msg==WM_LBUTTONDBLCLK && !app.busy()){
                // A double-click normally follows the first down/up selection.
                if(app.project.selectedClip()){app.openEditor();SetFocus(GetDlgItem(app.window,app.instrument()?ID_GRID:ID_CURSOR));}
                return 0;
            }
            if(!app.busy() && (msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||msg==WM_MOUSEMOVE)) {
                RECT r;GetClientRect(h,&r);
                int x=short(LOWORD(l)),y=short(HIWORD(l));
                unsigned pos=app.atX(x,r.right);
                if(msg==WM_LBUTTONDOWN) {
                    if(y<ruler && x>=gutter) {
                        if((w&MK_SHIFT) && app.snapped(pos)>app.project.cursor) {app.project.rangeEnd=app.snapped(pos);app.syncTimeline();}
                        else app.setCursor(app.snapped(pos));
                    } else if(y>=ruler) {
                        auto lane=size_t((y-ruler)/std::max(1L,(r.bottom-ruler)/long(std::max<size_t>(2,app.project.tracks.size()))));
                        if(lane>=app.project.tracks.size()) return 0;
                        bool changed=app.project.selected!=lane;
                        app.project.selected=lane;app.project.clipId.clear();
                        for(auto it=app.track().clips.rbegin();x>=gutter && it!=app.track().clips.rend();++it) {
                            if(pos<it->start || pos>=it->end()) continue;
                            app.project.clipId=it->id;app.oldStart=it->start;
                            app.dragX=x;app.dragFrame=pos;app.previewX=-1;
                            app.dragEdit=app.instrument()?Edit::Move:abs(x-app.xAt(it->start,r.right))<=4?Edit::Left:
                                abs(x-app.xAt(it->end(),r.right))<=4?Edit::Right:Edit::Move;
                            SetCapture(h);break;
                        }
                        if(changed) app.showTrack();else app.syncTimeline();
                        app.controls();
                    }
                } else if(msg==WM_MOUSEMOVE && app.dragX>=0 && (w&MK_LBUTTON)) {
                    app.previewX=x;InvalidateRect(h,nullptr,FALSE);
                } else if(msg==WM_LBUTTONUP && app.dragX>=0) {
                    bool moved=abs(x-app.dragX)>3;
                    app.dragX=app.previewX=-1;ReleaseCapture();
                    if(moved) {
                        if(app.dragEdit==Edit::Move) pos=unsigned(std::clamp<int64_t>(int64_t(app.oldStart)+pos-app.dragFrame,0,maxFrames));
                        app.project.edit(app.dragEdit,app.snapped(pos));
                    }
                    app.syncTimeline();app.controls();
                }
                return 0;
            }
            if(msg==WM_CAPTURECHANGED){app.dragX=app.previewX=-1;InvalidateRect(h,nullptr,FALSE);}
        } catch(const std::exception& e){app.say(wide(e.what()));app.syncTimeline();app.controls();}
        return DefSubclassProc(h,msg,w,l);
    }
    bool instrument() const {return project.tracks.at(project.selected).kind!=Instrument::Audio;}
    bool editorVisible() const {return !editorId.empty() && project.selectedClip() && editorId==project.clipId && instrument();}
    unsigned midiTime() const {
        return unsigned(std::min<ULONGLONG>(midiLimit,(GetTickCount64()-started)*rate/1000));
    }
    unsigned number(int id,unsigned maximum,unsigned minimum=1) {
        BOOL valid;auto n=GetDlgItemInt(window,id,&valid,FALSE);
        if(!valid || n<minimum || n>maximum)throw std::runtime_error("Value outside allowed range");
        return n;
    }
    static unsigned stepFrame(unsigned step){return (uint64_t(step)*barFrames+8)/16;}
    const Track* editorTrack() const {
        if(editorId.empty())return nullptr;
        for(const auto& t:project.tracks)for(const auto& c:t.clips)if(c.id==editorId)return &t;
        return nullptr;
    }
    const Clip* editorClip(const Track& t) const {
        auto found=std::find_if(t.clips.begin(),t.clips.end(),[&](auto& c){return c.id==editorId;});
        return found==t.clips.end()?nullptr:&*found;
    }
    unsigned pitchAt(unsigned row,Instrument kind) const {
        static const unsigned drums[]={46,42,45,39,38,36};
        return kind==Instrument::Drums?drums[row]:basePitch+11-row;
    }
    static unsigned rowCount(Instrument kind) {return kind==Instrument::Drums?6:12;}
    void combo(int control,const std::vector<std::wstring>& choices,int current) {
        auto h=GetDlgItem(window,control);SendMessageW(h,CB_RESETCONTENT,0,0);
        for(auto& name:choices)SendMessageW(h,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
        SendMessageW(h,CB_SETCURSEL,current,0);
    }
    void setupMidiTrack() {
        auto& t=track();
        ports=midiPorts();std::vector<std::wstring> names{L"Клавиатура ПК / мышь"};int current=t.port.empty()?0:-1;
        for(auto& p:ports){names.push_back(p.name);if(p.key==t.port)current=int(names.size()-1);}
        combo(ID_PORT,names,current);
        if(instrument()) {
            std::vector<std::wstring> sounds=t.kind==Instrument::Drums?std::vector<std::wstring>{L"Studio kit",L"Electronic kit"}:
                t.kind==Instrument::Bass?std::vector<std::wstring>{L"Round bass",L"Picked bass"}:
                std::vector<std::wstring>{L"Electric keys",L"Bell keys"};
            combo(ID_SOUND,sounds,int(t.sound));
        }
        midiArmed=false;CheckDlgButton(window,ID_REPLACE,BST_UNCHECKED);
    }
    static const wchar_t* fxName(Effect type) {
        switch(type){case Effect::EQ:return L"EQ";case Effect::Compressor:return L"Compressor";default:return L"Delay";}
    }
    void numeric(int id,int lo,int hi,int current){
        if(SendDlgItemMessage(window,id,CB_GETCOUNT,0,0)!=hi-lo+1 || id==ID_PARAM){
            std::vector<std::wstring> numbers;
            for(int i=lo;i<=hi;++i)numbers.push_back(std::to_wstring(i));
            combo(id,numbers,current-lo);
        }else SendDlgItemMessage(window,id,CB_SETCURSEL,current-lo,0);
    }
    void mixerControls() {
        auto& c=track().channel;
        bool active=!busy() || (liveMix && audio.playing());
        bool fx=fxIndex<c.fx.size();
        for(int id:{ID_CHANNELS,ID_DB,ID_PAN,ID_MUTE,ID_SOLO,ID_ADDTYPE})EnableWindow(GetDlgItem(window,id),active);
        EnableWindow(GetDlgItem(window,ID_FXADD),active && c.fx.size()<8);
        for(int id:{ID_CHAIN,ID_BYPASS,ID_BANK,ID_PARAM,ID_FXDEL})EnableWindow(GetDlgItem(window,id),active && fx);
        EnableWindow(GetDlgItem(window,ID_FXUP),active && fx && fxIndex>0);
        EnableWindow(GetDlgItem(window,ID_FXDOWN),active && fx && fxIndex+1<c.fx.size());
    }
    void mixerLayout(){
        for(int id=ID_CHANNELS;id<=ID_PARAM;++id)ShowWindow(GetDlgItem(window,id),mixerVisible?SW_SHOW:SW_HIDE);
        SetDlgItemTextW(window,ID_MIXER,mixerVisible?L"Монтаж":L"Mixer");
        if(!mixerVisible)return;
        auto& c=track().channel;
        auto list=GetDlgItem(window,ID_CHANNELS);
        SendMessage(list,LB_RESETCONTENT,0,0);
        for(auto& t:project.tracks){
            auto label=(t.channel.mute?std::wstring(L"M · "):L"")+(t.channel.solo?L"S · ":L"")+t.name+L"  "+std::to_wstring(t.channel.db)+L" дБ";
            SendMessage(list,LB_ADDSTRING,0,LPARAM(label.c_str()));
        }
        SendMessage(list,LB_SETCURSEL,project.selected,0);
        numeric(ID_DB,-60,12,c.db);numeric(ID_PAN,-100,100,c.pan);
        CheckDlgButton(window,ID_MUTE,c.mute);CheckDlgButton(window,ID_SOLO,c.solo);
        std::vector<std::wstring> chain;
        for(auto& fx:c.fx)chain.push_back(std::to_wstring(chain.size()+1)+L". "+fxName(fx.type)+(fx.bypass?L" · bypass":L""));
        fxIndex=c.fx.empty()?0:std::min(fxIndex,c.fx.size()-1);
        combo(ID_CHAIN,chain,c.fx.empty()?-1:int(fxIndex));
        if(!c.fx.empty()){
            auto& f=c.fx[fxIndex];CheckDlgButton(window,ID_BYPASS,f.bypass);
            SendDlgItemMessage(window,ID_BANK,CB_SETCURSEL,f.bankB,0);
            auto [lo,hi]=limits(f.type);numeric(ID_PARAM,lo,hi,f.amount[f.bankB]);
            SetDlgItemTextW(window,ID_PARAMLABEL,f.type==Effect::EQ?L"Верхние частоты, дБ":f.type==Effect::Delay?L"Эхо 250 мс, %":L"Порог 4:1, дБFS");
        }else{
            SetDlgItemTextW(window,ID_PARAMLABEL,L"");SendDlgItemMessage(window,ID_PARAM,CB_RESETCONTENT,0,0);
            CheckDlgButton(window,ID_BYPASS,FALSE);SendDlgItemMessage(window,ID_BANK,CB_SETCURSEL,-1,0);
        }
        mixerControls();
    }
    bool mixCommand(int id,int event) {
        if(id==ID_MIXER && event==BN_CLICKED){
            mixerVisible=!mixerVisible;editorId.clear();midiLayout();controls();return true;
        }
        if(!mixerVisible || id<ID_CHANNELS || id>ID_PARAM || !IsWindowEnabled(GetDlgItem(window,id)))return false;
        if(id==ID_CHANNELS && event==LBN_SELCHANGE){
            project.selected=size_t(SendDlgItemMessage(window,id,LB_GETCURSEL,0,0));
            project.clipId=track().clips.empty()?L"":track().clips.back().id;fxIndex=0;showTrack();controls();return true;
        }
        bool button=id==ID_MUTE || id==ID_SOLO || id==ID_BYPASS || id==ID_FXADD || id==ID_FXDEL || id==ID_FXUP || id==ID_FXDOWN;
        if(event!=(button?BN_CLICKED:CBN_SELCHANGE))return false;
        Channel c=track().channel;
        switch(id){
        case ID_CHAIN:fxIndex=size_t(selection(id));mixerLayout();return true;
        case ID_DB:c.db=selection(id)-60;break;
        case ID_PAN:c.pan=selection(id)-100;break;
        case ID_MUTE:c.mute=IsDlgButtonChecked(window,id)!=0;break;
        case ID_SOLO:c.solo=IsDlgButtonChecked(window,id)!=0;break;
        case ID_FXADD:c.fx.push_back(defaultSlot(Effect(selection(ID_ADDTYPE))));fxIndex=c.fx.size()-1;break;
        case ID_FXDEL:c.fx.erase(c.fx.begin()+fxIndex);break;
        case ID_FXUP:std::swap(c.fx.at(fxIndex),c.fx.at(fxIndex-1));--fxIndex;break;
        case ID_FXDOWN:std::swap(c.fx.at(fxIndex),c.fx.at(fxIndex+1));++fxIndex;break;
        case ID_BYPASS:c.fx.at(fxIndex).bypass=IsDlgButtonChecked(window,id)!=0;break;
        case ID_BANK:c.fx.at(fxIndex).bankB=selection(id)==1;break;
        case ID_PARAM:{
            auto& f=c.fx.at(fxIndex);f.amount[f.bankB]=limits(f.type).first+selection(id);break;
        }
        default:return false;
        }
        project.setChannel(c);
        if(liveMix)liveMix->channel(project.selected,c);
        mixerLayout();listTracks();controls();InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);return true;
    }
    void midiLayout() {
        auto edited=editorTrack();bool ins=instrument(),open=edited!=nullptr;
        auto show=[&](int id,bool on){ShowWindow(GetDlgItem(window,id),on?SW_SHOW:SW_HIDE);};
        show(ID_INPUT,!ins);show(ID_PORT,ins);show(ID_SOUND,ins);show(ID_LATENCY,!ins);
        SetDlgItemTextW(window,ID_LEVELTITLE,ins?L"Исполнение":L"Уровень входа");
        show(ID_ALIGN,!ins);show(ID_LATHINT,!ins);show(ID_METER,!ins);show(ID_REPLACE,ins);
        SetDlgItemTextW(window,ID_LATLABEL,ins?L"Тембр":L"Сдвиг, мс");
        SetDlgItemTextW(window,ID_INPUTLABEL,ins?L"MIDI-вход":L"Вход");
        SetDlgItemTextW(window,ID_IMPORT,ins?L"Импорт MIDI…":L"Импорт WAV…");
        for(int id:{ID_CURSORLABEL,ID_CURSOR,ID_BARLABEL,ID_BAR,ID_GO,ID_END,ID_CLEAR,ID_RANGE,ID_MOVE,ID_LEFT,ID_RIGHT,ID_SPLIT,
                    ID_FADELABEL,ID_FADEMS,ID_FADEIN,ID_FADEOUT,ID_INFO})show(id,!open && !mixerVisible);
        for(int id:{ID_GRIDTITLE,ID_GRID,ID_BARBACK,ID_BARFORWARD,ID_DOWN,ID_UP,ID_LOOP,ID_QUANT,ID_PORTHELP,ID_VELOCITY,ID_LEN,ID_PATTERN})show(id,open && !mixerVisible);
        show(ID_EDITOR,!mixerVisible && (open || (ins && project.selectedClip())));
        mixerLayout();
        if(open){
            SetDlgItemTextW(window,ID_EDITOR,editorVisible() || !ins?L"Монтаж":L"Редактор");
            std::wstring title=(edited->kind==Instrument::Drums?L"Шаги Drums":L"Piano roll · "+edited->name)+
                std::wstring(L" · такт клипа ")+std::to_wstring(gridPage+1)+L" · 1/16";
            SetDlgItemTextW(window,ID_GRIDTITLE,title.c_str());
            InvalidateRect(GetDlgItem(window,ID_GRID),nullptr,FALSE);
        } else SetDlgItemTextW(window,ID_EDITOR,L"Редактор");
    }
    void openEditor() {
        mixerVisible=false;
        if(instrument() && project.selectedClip()){
            editorId=project.clipId;gridPage=0;
            basePitch=track().kind==Instrument::Bass?36:60;
            if(!project.selectedClip()->notes.empty())
                basePitch=std::min(116u,project.selectedClip()->notes.front().pitch/12*12);
        } else editorId.clear();
        midiLayout();controls();
    }
    void updateNotes(std::vector<Note> notes) {
        project.setNotes(std::move(notes));
        if(looping)layer.pattern(project.renderPattern(*project.selectedClip(),track().kind,track().sound));
        syncTimeline();controls();
    }
    void paintGrid(HWND h) {
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
        FillRect(dc,&r,GetSysColorBrush(COLOR_WINDOW));
        if(auto edited=editorTrack()){
            auto font=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0)));
            SetBkMode(dc,TRANSPARENT);
            constexpr int margin=62;
            auto rows=rowCount(edited->kind);auto clip=editorClip(*edited);
            auto x=[&](unsigned local){return margin+int(int64_t(local-gridPage*barFrames)*(r.right-margin)/barFrames);};
            for(unsigned row=0;row<rows;++row){
                auto pitch=pitchAt(row,edited->kind);
                static const wchar_t* names[]={L"C",L"C♯",L"D",L"D♯",L"E",L"F",L"F♯",L"G",L"G♯",L"A",L"A♯",L"B"};
                static const wchar_t* drums[]={L"Open hat",L"Hi-hat",L"Tom",L"Clap",L"Snare",L"Kick"};
                std::wstring label=edited->kind==Instrument::Drums?drums[row]:names[pitch%12]+std::to_wstring(int(pitch/12)-1);
                RECT key={0,LONG(row*r.bottom/rows),margin,LONG((row+1)*r.bottom/rows)};
                SetTextColor(dc,RGB(27,48,62));
                DrawTextW(dc,label.c_str(),-1,&key,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                for(unsigned step=0;step<16;++step){
                    RECT cell={margin+LONG(step*(r.right-margin)/16),key.top,margin+LONG((step+1)*(r.right-margin)/16),key.bottom};
                    FillRect(dc,&cell,GetSysColorBrush((step/4)%2?COLOR_BTNFACE:COLOR_WINDOW));FrameRect(dc,&cell,GetSysColorBrush(COLOR_3DLIGHT));
                }
                for(auto& n:clip->notes){
                    unsigned first=std::max(gridPage*barFrames,n.start),end=std::min((gridPage+1)*barFrames,n.end());
                    if(n.pitch!=pitch || first>=end)continue;
                    RECT box={x(first)+1,key.top+1,std::max(x(first)+3,x(end)-1),key.bottom-1};
                    auto brush=CreateSolidBrush(RGB(30,80+n.velocity,130));FillRect(dc,&box,brush);DeleteObject(brush);
                }
            }
            SelectObject(dc,font);
        }
        EndPaint(h,&ps);
    }
    void receive(unsigned msg,unsigned frame) {
        if(!midiRecording)return;
        unsigned status=msg&255,key=(msg>>8)&127,v=(msg>>16)&127;
        frame=std::min(frame,midiLimit);
        lastEvent=std::max(lastEvent,frame);pass.message(status,key,v,frame);
        if((status&240)==176){
            for(unsigned k=0;k<128;++k)layer.gate(k,pass.velocity(k),false);
        }else if((status&240)==128 || (status&240)==144)
            layer.gate(key,pass.velocity(key),(status&240)==144 && v);
    }
    void keyEvent(unsigned pitch,bool on,unsigned velocity=96){
        receive((on?0x90:0x80)|(track().kind==Instrument::Drums?9:0)|(pitch<<8)|(velocity<<16),midiTime());
    }
    void gridMouse(HWND h,UINT msg,int x,int y,WPARAM flags) {
        if(!editorVisible() || (busy() && !midiRecording && !looping))return;
        RECT r;GetClientRect(h,&r);constexpr int margin=62;auto rows=rowCount(track().kind);
        unsigned row=std::clamp<int>(y*int(rows)/std::max(1L,r.bottom),0,rows-1),pitch=pitchAt(row,track().kind);
        unsigned col=std::clamp<int>((x-margin)*16/std::max(1L,r.right-margin),0,15);
        unsigned step=gridPage*16+col,frame=stepFrame(step),end=stepFrame(step+1);
        if(msg==WM_LBUTTONUP && mousePitch>=0){keyEvent(mousePitch,false);mousePitch=-1;ReleaseCapture();return;}
        if(midiRecording){
            if(msg==WM_LBUTTONDOWN && track().port.empty()){
                mousePitch=int(pitch);SetCapture(h);keyEvent(pitch,true,number(ID_VELOCITY,127));
            }
            return;
        }
        if(x<margin)return;
        auto notes=project.selectedClip()->notes;
        auto it=std::find_if(notes.begin(),notes.end(),[&](auto& n){return n.pitch==pitch && n.start<end && n.end()>frame;});
        if(msg==WM_RBUTTONDOWN || (msg==WM_LBUTTONDOWN && track().kind==Instrument::Drums && it!=notes.end() && !(flags&MK_SHIFT))){
            if(it!=notes.end()){notes.erase(it);updateNotes(std::move(notes));}
            return;
        }
        if(msg==WM_LBUTTONDOWN){
            if(it!=notes.end() && !(flags&MK_SHIFT)){
                dragNote=int(it-notes.begin());dragStep=step;SetCapture(h);return;
            }
            auto length=stepFrame(step+number(ID_LEN,16))-frame,velocity=number(ID_VELOCITY,127);
            if(it!=notes.end()){it->length=length;it->velocity=velocity;it->voiceOffset=it->originalLength=0;}
            else notes.push_back({frame,length,pitch,velocity,track().kind==Instrument::Drums?9u:0u});
            updateNotes(std::move(notes));
        }else if(msg==WM_LBUTTONUP && dragNote>=0){
            auto index=dragNote;dragNote=-1;ReleaseCapture();auto& n=notes.at(index);
            n.start=unsigned(std::max<int64_t>(0,int64_t(n.start)+frame-stepFrame(dragStep)));n.pitch=pitch;updateNotes(std::move(notes));
        }
    }
    static LRESULT CALLBACK gridProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto& app=*reinterpret_cast<StudioWindow*>(data);
        try {
            if(msg==WM_PAINT){app.paintGrid(h);return 0;}
            if(msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_LBUTTONUP){
                app.gridMouse(h,msg,short(LOWORD(l)),short(HIWORD(l)),w);return 0;
            }
            if(msg==WM_CAPTURECHANGED){
                app.dragNote=-1;
                if(app.mousePitch>=0){app.keyEvent(app.mousePitch,false);app.mousePitch=-1;}
            }
        }catch(const std::exception& e){app.say(wide(e.what()));}
        return DefSubclassProc(h,msg,w,l);
    }
    void startMidi() {
        if(project.cursor>=maxFrames)throw std::runtime_error("No recording space");
        midiLimit=(project.rangeEnd>project.cursor?project.rangeEnd:maxFrames)-project.cursor;
        replacing=IsDlgButtonChecked(window,ID_REPLACE)==BST_CHECKED;
        lastEvent=0;pass={};pcDown.fill(-1);mousePitch=-1;layer.prepare(track().kind,track().sound);
        auto backing=project.mix(replacing?int(project.selected):-1,project.cursor);
        audio.play(std::move(backing),outputs.at(selection(ID_OUTPUT)),&layer);
        started=GetTickCount64();
        try {
            if(!track().port.empty()){
                auto active=midiPorts();auto p=std::find_if(active.begin(),active.end(),[&](auto& v){return v.key==track().port;});
                if(p==active.end())throw std::runtime_error("MIDI controller disconnected");
                midiIn.open(window,p->index);
            }
        }catch(...){audio.stopPlaying();throw;}
        midiRecording=true;SetFocus(GetDlgItem(window,ID_GRID));
        say(track().kind==Instrument::Drums?L"Запись Drums · A бочка, S малый, D хай-хэт":L"Запись MIDI · A W S E D F T G Y H U J K");
    }
    void finishMidi(bool lostPort) {
        unsigned end=std::max(lastEvent,midiTime());
        midiIn.stop([&](unsigned data,DWORD ms){
            auto frame=uint64_t(ms)*rate/1000;
            if(frame<=end)receive(data,unsigned(frame));
        });
        midiRecording=false;layer.silence();audio.stopPlaying();pass.finish(end);
        project.midiTake(project.cursor,project.cursor+end,pass.notes,replacing);
        midiArmed=!lostPort;mousePitch=-1;pcDown.fill(-1);if(GetCapture()==GetDlgItem(window,ID_GRID))ReleaseCapture();CheckDlgButton(window,ID_REPLACE,BST_UNCHECKED);
        editorId=project.clipId;syncTimeline();controls();
        say(lostPort?L"MIDI-вход отключён. Ноты завершены, проход сохранён.":L"MIDI-проход завершён. «Отменить» вернёт партию до записи.");
    }
    void controls() {
        bool busy = audio.recording() || audio.playing();
        auto en = [&](int id, bool enabled) { EnableWindow(GetDlgItem(window,id), enabled); };
        for (int id : {ID_INPUT, ID_OUTPUT, ID_NAME, ID_REFRESH, ID_TRACK, ID_SAVE, ID_NEW, ID_LOAD, ID_LATENCY}) en(id, !busy);
        en(ID_ARM, !busy && (instrument()?(!midiArmed && selection(ID_PORT)>=0):(!audio.armed() && selection(ID_INPUT)>=0)) && GetWindowTextLengthW(GetDlgItem(window,ID_NAME)) > 0);
        en(ID_ADD,!busy && project.tracks.size()<8);
        for(int id:{ID_TYPE,ID_PORT,ID_SOUND,ID_REPLACE,ID_EDITOR,ID_PATTERN})en(id,!busy);
        for(int id:{ID_DOWN,ID_UP,ID_BARBACK,ID_BARFORWARD,ID_QUANT,ID_VELOCITY,ID_LEN})en(id,editorVisible() && (!busy || looping));
        en(ID_PATTERN,!busy && editorVisible());en(ID_GRID,editorVisible());
        en(ID_LOOP,editorVisible() && (!busy || looping) && selection(ID_OUTPUT)>=0);
        if(mixerVisible)mixerControls();
        en(ID_EXPORT,!busy && hasMusic());
        auto clip=project.selectedClip();
        en(ID_ALIGN,!busy && clip && clip->captureSkip);
        for(int id:{ID_CLIPS,ID_SNAP,ID_BAR,ID_CURSOR,ID_GO,ID_END,ID_CLEAR,ID_IMPORT,ID_ZIN,ID_ZOUT,ID_PREV,ID_NEXT}) en(id,!busy);
        for(int id:{ID_MOVE,ID_LEFT,ID_RIGHT,ID_SPLIT,ID_FADEIN,ID_FADEOUT,ID_FADEMS}) en(id,!busy && clip && (!instrument() || id==ID_MOVE));
        en(ID_UNDO,!busy && project.canUndo());en(ID_REDO,!busy && project.canUndo(true));
        en(ID_RECORD, !busy && (instrument()?midiArmed:audio.armed()) && selection(ID_OUTPUT)>=0);
        en(ID_STOP, busy);
        en(ID_PLAY, !busy && hasMusic() && selection(ID_OUTPUT) >= 0);
        en(ID_OPEN, !busy && !last.empty());
    }
    void arm() {
        if(instrument()){
            if(selection(ID_PORT)<0)throw std::runtime_error("Choose a MIDI input");
            midiArmed=true;openEditor();say(L"MIDI-вход готов. Нажмите «Запись».");return;
        }
        const auto& ep = inputs.at(selection(ID_INPUT));
        audio.monitor(ep);
        track().input=ep.key();
        remember(L"Input", ep.key());
        say(L"Вход готов · " + ep.name + L" · " + audio.format(false));
    }
    void stop(bool resume, bool disconnected = false) {
        if(midiRecording){finishMidi(disconnected);return;}
        if(looping){looping=false;audio.stopPlaying();SetDlgItemTextW(window,ID_LOOP,L"Цикл");controls();return;}
        if (audio.recording()) {
            bool capped = audio.needsStop();
            last = project.finishTake(audio,project.selected,pendingId,skip);
            SetDlgItemTextW(window, ID_PATH, last.c_str());

            listTracks(); syncTimeline();
            if (resume && !disconnected) arm();
            say(disconnected ? L"Вход отключён. Полученная часть сохранена. Обновите устройства." :
                capped ? L"Достигнуто ограничение 30 минут. WAV сохранён." : L"WAV сохранён. Нажмите «Прослушать» или «Открыть WAV».");
        } else if (audio.playing()) {
            audio.stopPlaying(); liveMix.reset(); tail = 0;
            say(L"Воспроизведение завершено.");
        }
    }
    void tick() {
        if(midiRecording){
            if(!track().port.empty() && GetTickCount64()-portChecked>250){
                portChecked=GetTickCount64();auto active=midiPorts();
                if(std::none_of(active.begin(),active.end(),[&](auto& p){return p.key==track().port;})){finishMidi(true);return;}
            }
            if(midiTime()>=midiLimit || audio.outputLost()){finishMidi(audio.outputLost());return;}
        }
        if (audio.captureLost()) {
            if (audio.recording()) stop(false, true);
            else { audio.disarm(); say(L"Вход отключён. Обновите устройства и выберите доступный вход."); }
            controls();
        }
        bool punchEnd=project.rangeEnd>project.cursor && GetTickCount64()-started>
            (uint64_t(skip)+project.rangeEnd-project.cursor)*1000/rate+200;
        if (audio.recording() && (audio.needsStop() || punchEnd)) { stop(true); controls(); }
        if (audio.playing() && (audio.playbackEnded() || (liveMix && liveMix->ended()))) {
            if (!tail) tail = GetTickCount64();
            if (GetTickCount64() - tail > 200) { stop(false); controls(); }
        } else if (audio.playing() && audio.outputLost()) {
            looping=false;SetDlgItemTextW(window,ID_LOOP,L"Цикл");audio.stopPlaying(); liveMix.reset(); say(L"Выход отключён. Обновите устройства и выберите другой выход."); controls();
        }
        InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
        int master=audio.readMasterPeak();
        auto masterText=master?L"Master "+std::to_wstring(int(std::round(20*std::log10(master/32768.))))+L" дБFS":L"Master —";
        SetDlgItemTextW(window,ID_MASTER,masterText.c_str());
        int peak = audio.readPeak();
        double db = peak ? 20.0 * std::log10(peak/32768.0) : -90;
        int level = static_cast<int>(std::clamp(db + 80.0, 0.0, 80.0) * 100.0/80.0);
        SendDlgItemMessageW(window, ID_METER, PBM_SETPOS, level, 0);
        std::wstring meter = peak ? std::to_wstring(static_cast<int>(std::round(db))) + L" dBFS" : L"—";
        if (audio.recording() && GetTickCount64()-started<1500) meter += L"   Отсчёт " + std::to_wstring(3-(GetTickCount64()-started)/500);
        else if (audio.recording()) meter += L"   •   " + std::to_wstring((GetTickCount64()-started)/1000) + L" с";
        SetDlgItemTextW(window, ID_PEAK, instrument()?(midiRecording?L"● MIDI":L"MIDI"):meter.c_str());
    }
public:
    explicit StudioWindow(Path file):initial(std::move(file)) {}
    bool pcKey(const MSG& m) {
        if(!midiRecording || !track().port.empty() || (m.message!=WM_KEYDOWN && m.message!=WM_KEYUP))return false;
        unsigned scan=(m.lParam>>16)&255;
        static const unsigned scans[]={30,17,31,18,32,33,20,34,21,35,22,36,37};
        static const unsigned pads[]={30,31,32,33,34,35};
        bool drums=track().kind==Instrument::Drums;
        const auto* keys=drums?pads:scans;size_t count=drums?6:13;
        auto found=std::find(keys,keys+count,scan);if(found==keys+count)return false;
        static const unsigned drumPitch[]={36,38,42,46,45,39};
        if(m.message==WM_KEYDOWN && pcDown[scan]<0){
            unsigned pitch=drums?drumPitch[found-keys]:std::min(127u,basePitch+unsigned(found-keys));
            pcDown[scan]=pitch;keyEvent(pitch,true);
        }else if(m.message==WM_KEYUP && pcDown[scan]>=0){keyEvent(pcDown[scan],false);pcDown[scan]=-1;}
        return true;
    }
    INT_PTR handle(HWND h, UINT msg, WPARAM wp,LPARAM lp) {
        window = h;
        try {
            if (msg == WM_INITDIALOG) {
                try { project=initial.empty()?Project::create(projects):Project::open(initial); }
                catch (const std::exception& ex) {
                    MessageBoxW(h,wide(ex.what()).c_str(),L"MaxStudio",MB_ICONERROR);
                    DestroyWindow(h); return TRUE;
                }
                SetWindowTextW(h,L"MaxStudio " STUDIO_VERSION L" · Аудио и MIDI");
                combo(ID_ADDTYPE,{L"EQ",L"Compressor",L"Delay"},0);combo(ID_BANK,{L"A",L"B"},0);
                combo(ID_TYPE,{L"Audio",L"Drums",L"Bass",L"Keys"},0);
                SetDlgItemInt(h,ID_VELOCITY,96,FALSE);SetDlgItemInt(h,ID_LEN,1,FALSE);
                SetWindowSubclass(GetDlgItem(h,ID_GRID),gridProc,1,reinterpret_cast<DWORD_PTR>(this));
                SetWindowSubclass(GetDlgItem(h,ID_TIMELINE),timelineProc,1,reinterpret_cast<DWORD_PTR>(this));
                CheckDlgButton(h,ID_SNAP,BST_CHECKED);
                SetDlgItemInt(h,ID_BAR,1,FALSE);SetDlgItemInt(h,ID_FADEMS,50,FALSE);
                reveal(project.cursor);
                SetDlgItemInt(h,ID_LATENCY,40,FALSE);
                SendDlgItemMessageW(h,ID_NAME,EM_SETLIMITTEXT,64,0);
                showTrack();
                SetTimer(h, 1, 80, nullptr);
                refresh(); controls(); return TRUE;
            }
            if(msg==MidiInput::packet && midiRecording){receive(unsigned(wp),unsigned(std::min<uint64_t>(midiLimit,uint64_t(DWORD(lp))*rate/1000)));return TRUE;}
            if(msg==WM_DESTROY){PostQuitMessage(0);return TRUE;}
            if(midiRecording && (msg==MidiInput::lost || (msg==WM_ACTIVATEAPP && !wp && track().port.empty()))){finishMidi(msg==MidiInput::lost);return TRUE;}
            if (msg == WM_TIMER) { tick(); return TRUE; }
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
                if (audio.recording() || audio.playing()) stop(false);
                project.save();
                KillTimer(h,1); DestroyWindow(h); return TRUE;
            }
            if (msg != WM_COMMAND) return FALSE;
            int id = LOWORD(wp), event = HIWORD(wp);
            if(mixCommand(id,event))return TRUE;
            if (id == ID_NAME && event == EN_CHANGE) { if (audio.armed()) audio.disarm();
                wchar_t text[65]{}; GetDlgItemTextW(h,ID_NAME,text,65);
                if (!project.tracks.empty()) track().name=text;
                listTracks(); controls(); return TRUE; }
            if(id==ID_TRACK && event==CBN_SELCHANGE) {
                project.selected=static_cast<size_t>(selection(ID_TRACK));
                project.clipId=track().clips.empty()?L"":track().clips.back().id;showTrack(); controls(); return TRUE;
            }
            if(id==ID_CLIPS && event==CBN_SELCHANGE) {
                project.clipId=track().clips.at(selection(ID_CLIPS)).id;syncTimeline();controls();return TRUE;
            }
            if(id==ID_CURSOR && event==EN_KILLFOCUS && !updating && !busy()) {
                BOOL ok;auto pos=GetDlgItemInt(h,ID_CURSOR,&ok,FALSE);
                if(ok && pos<=maxFrames) setCursor(snapped(pos));else syncTimeline();
                return TRUE;
            }
            if(id==ID_SOUND && event==CBN_SELCHANGE){project.setSound(selection(ID_SOUND));syncTimeline();controls();return TRUE;}
            if(id==ID_PORT && event==CBN_SELCHANGE){auto index=selection(ID_PORT);track().port=index?ports.at(index-1).key:L"";project.save();midiArmed=false;controls();return TRUE;}
            if (id == ID_INPUT && event == CBN_SELCHANGE) {
                audio.disarm(); track().input=inputs.at(selection(ID_INPUT)).key(); say(L"Вход выбран. Нажмите «Подготовить» для проверки уровня.");
            } else if (id == ID_OUTPUT && event == CBN_SELCHANGE) {
                remember(L"Output", outputs.at(selection(ID_OUTPUT)).key());
            } else if (event == BN_CLICKED && IsWindowEnabled(GetDlgItem(h,id))) {
                switch (id) {
                case ID_ADD:
                    project.add(Instrument(selection(ID_TYPE))); showTrack(); project.save();
                    say(instrument()?L"Двойной щелчок по клипу откроет редактор MIDI.":L"Выберите вход и нажмите «Подготовить»."); break;
                case ID_NEW: {
                    project.save(); auto next=Project::create(projects);
                    project=std::move(next); pageStart=0; showTrack(); say(L"Новый проект."); break;
                }
                case ID_SAVE: {
                    auto path=choose(true,false); if(path.empty()) break;
                    project.saveAs(path); showTrack(); say(L"Проект сохранён: "+path.wstring()); break;
                }
                case ID_LOAD: {
                    auto path=choose(false,false); if(path.empty()) break;
                    project.save();
                    if (!std::filesystem::equivalent(path,project.manifest)) project=Project::open(path);
                    reveal(project.cursor); showTrack(); say(L"Проект открыт: "+project.manifest.wstring()); break;
                }
                case ID_EXPORT: {
                    auto path=exportDialog(h,project,exportSettings);
                    say(path.empty()?L"Экспорт отменён.":L"Экспорт завершён · "+path.wstring());break;
                }
                case ID_GO: case ID_END: {
                    BOOL ok;unsigned bar=GetDlgItemInt(h,ID_BAR,&ok,FALSE);
                    if(!ok || !bar || bar>maxFrames/barFrames) throw std::runtime_error("Invalid bar");
                    if(id==ID_GO) setCursor((bar-1)*barFrames);
                    else {
                        if(bar*barFrames<=project.cursor) throw std::runtime_error("End must follow cursor");
                        project.rangeEnd=bar*barFrames;syncTimeline();
                    }
                    break;
                }
                case ID_CLEAR:project.rangeEnd=0;syncTimeline();break;
                case ID_ZIN:case ID_ZOUT:
                    pageBars=id==ID_ZIN?std::max(1u,pageBars/2):std::min(64u,pageBars*2);
                    reveal(project.cursor);syncTimeline();break;
                case ID_NEXT:case ID_PREV:
                    pageStart=unsigned(std::clamp<int64_t>(int64_t(pageStart)+(id==ID_NEXT?1:-1)*int64_t(pageBars*barFrames),0,maxFrames-pageBars*barFrames));
                    syncTimeline();break;
                case ID_MOVE:case ID_LEFT:case ID_RIGHT:case ID_SPLIT:
                    project.edit(id==ID_MOVE?Edit::Move:id==ID_LEFT?Edit::Left:id==ID_RIGHT?Edit::Right:Edit::Split,project.cursor);
                    syncTimeline();break;
                case ID_FADEIN:case ID_FADEOUT: {
                    BOOL ok;auto ms=GetDlgItemInt(h,ID_FADEMS,&ok,FALSE);
                    if(!ok || ms>1800000) throw std::runtime_error("Invalid fade length");
                    project.edit(id==ID_FADEIN?Edit::FadeIn:Edit::FadeOut,unsigned(uint64_t(ms)*rate/1000));
                    syncTimeline();break;
                }
                case ID_UNDO:case ID_REDO:project.undo(id==ID_REDO);reveal(project.cursor);showTrack();break;
                case ID_IMPORT: {
                    auto path=choose(false,true,instrument());if(path.empty()) break;
                    if(instrument())project.importMidi(path);else project.importWave(path);
                    showTrack();say(instrument()?L"MIDI добавлен на курсоре.":L"WAV добавлен на курсоре.");break;
                }
                case ID_REFRESH: refresh();setupMidiTrack();midiLayout();break;
                case ID_EDITOR: if(editorVisible() || !instrument()){editorId.clear();midiLayout();}else openEditor();break;
                case ID_DOWN:basePitch=basePitch>=12?basePitch-12:0;midiLayout();break;
                case ID_UP:basePitch=std::min(116u,basePitch+12);midiLayout();break;
                case ID_BARBACK:if(gridPage)--gridPage;midiLayout();break;
                case ID_BARFORWARD:if((gridPage+1)*barFrames<maxFrames-project.selectedClip()->start)++gridPage;midiLayout();break;
                case ID_QUANT: {
                    auto notes=project.selectedClip()->notes;
                    for(auto& n:notes)n.start=stepFrame(unsigned((uint64_t(n.start)*16+barFrames/2)/barFrames));
                    updateNotes(std::move(notes));break;
                }
                case ID_PATTERN: {
                    project.newPattern();openEditor();syncTimeline();break;
                }
                case ID_LOOP:
                    if(looping)stop(false);
                    else {
                        layer.prepare(track().kind,track().sound);
                        layer.pattern(project.renderPattern(*project.selectedClip(),track().kind,track().sound));
                        audio.play({},outputs.at(selection(ID_OUTPUT)),&layer);looping=true;started=GetTickCount64();SetDlgItemTextW(h,ID_LOOP,L"Стоп");
                    }break;
                case ID_ARM: arm(); break;
                case ID_ALIGN: {
                    BOOL valid=FALSE;
                    auto ms=GetDlgItemInt(h,ID_LATENCY,&valid,FALSE);
                    if(!valid || ms>500) throw std::runtime_error("Latency must be 0..500 ms");
                    auto offset=Session::leadFrames+ms*rate/1000;
                    project.edit(Edit::Align,offset);syncTimeline();
                    say(L"Сдвиг сохранён для дорожки «"+track().name+L"». Прослушайте микс.");
                    break;
                }
                case ID_RECORD: {
                    if(instrument()){startMidi();break;}
                    BOOL valid=FALSE; auto latency=GetDlgItemInt(h,ID_LATENCY,&valid,FALSE);
                    if (!valid || latency>500) throw std::runtime_error("Latency must be 0..500 ms");
                    auto backing=project.mix(static_cast<int>(project.selected),project.cursor);
                    pendingId=uuid(); skip=Session::leadFrames+latency*rate/1000;
                    project.save(); project.stageTake(project.selected,pendingId,skip);
                    audio.overdub(project.manifest.parent_path()/(pendingId+L".wav"),inputs.at(selection(ID_INPUT)),
                                  outputs.at(selection(ID_OUTPUT)),std::move(backing));
                    started = GetTickCount64(); say(L"Три щелчка отсчёта, затем играйте. «Стоп» сохранит дубль."); break;
                }
                case ID_STOP: stop(true); break;
                case ID_PLAY: {
                    const auto& output = outputs.at(selection(ID_OUTPUT));
                    if(project.cursor>=project.duration())throw std::runtime_error("No audio after cursor");
                    auto mixer=std::make_unique<Mixer>(project,project.cursor,project.duration());
                    audio.play({},output,mixer.get());liveMix=std::move(mixer); started=GetTickCount64();tail = 0;
                    say(L"Воспроизведение · " + output.name + L" · " + audio.format(true)); break;
                }
                case ID_OPEN:
                    if (reinterpret_cast<INT_PTR>(ShellExecuteW(h,L"open",last.c_str(),nullptr,nullptr,SW_SHOWNORMAL)) <= 32)
                        throw std::runtime_error("Cannot open default WAV player");
                    say(L"Windows передала WAV выбранному по умолчанию проигрывателю.");
                    break;
                default: return FALSE;
                }
            }
            controls(); return TRUE;
        } catch (const std::exception& e) {
            say(L"Ошибка: " + wide(e.what()));
            controls(); return TRUE;
        }
    }
};
INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) SetWindowLongPtrW(h, DWLP_USER, lp);
    auto* app = reinterpret_cast<StudioWindow*>(GetWindowLongPtrW(h,DWLP_USER));
    return app ? app->handle(h,msg,wp,lp) : FALSE;
}
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_PROGRESS_CLASS}; InitCommonControlsEx(&cc);
    try {
        int argc=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
        Path initial;
        if (args && argc==2) initial=std::filesystem::absolute(args[1]);
        if (args) LocalFree(args);
        StudioWindow app(initial);
        HWND window=CreateDialogParamW(instance,MAKEINTRESOURCEW(DIALOG_MAIN),nullptr,dialog,reinterpret_cast<LPARAM>(&app));
        if(!window || !IsWindow(window))return 1;
        ShowWindow(window,SW_SHOW);
        MSG message;
        while(IsWindow(window) && GetMessageW(&message,nullptr,0,0)>0) {
            if(app.pcKey(message) || IsDialogMessageW(window,&message))continue;
            TranslateMessage(&message);DispatchMessageW(&message);
        }
        return 0;
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, studio::wide(e.what()).c_str(), L"MaxStudio", MB_ICONERROR);
        return 1;
    }
}

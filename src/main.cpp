#include <algorithm>
#include "project.hpp"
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
    Session audio;
    Path root=dataFolder(), projects=root/L"Projects", last;
    Project project;
    Path initial;

    std::wstring pendingId;
    unsigned skip=0;
    Track& track() { return project.tracks.at(project.selected); }
    bool hasMusic() const {
        return std::any_of(project.tracks.begin(),project.tracks.end(),[](const Track& t){return !t.clips.empty();});
    }
    Path choose(bool save,bool wav) {
        wchar_t buffer[32768]{};
        OPENFILENAMEW picker{sizeof(picker)};
        picker.hwndOwner=window; picker.lpstrFile=buffer; picker.nMaxFile=32768;
        picker.lpstrFilter=wav?L"Stereo WAV\0*.wav\0":L"MaxStudio project\0*.maxstudio\0";
        picker.lpstrDefExt=wav?L"wav":L"maxstudio";
        auto folder=project.manifest.parent_path().wstring();
        picker.lpstrInitialDir=folder.c_str();
        picker.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        return (save?GetSaveFileNameW(&picker):GetOpenFileNameW(&picker))?Path(buffer):Path{};
    }
    void listTracks() {
        SendDlgItemMessageW(window,ID_TRACK,CB_RESETCONTENT,0,0);
        for (auto& t:project.tracks) {
            auto label=t.name+(t.clips.empty()?L"":L"  • WAV");
            SendDlgItemMessageW(window,ID_TRACK,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendDlgItemMessageW(window,ID_TRACK,CB_SETCURSEL,project.selected,0);
    }
    void showTrack() {
        audio.disarm();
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
        if (!project.tracks.empty() && !track().input.empty()) inputKey=track().input;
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
        last=c?project.media(c->source):Path{};
        SetDlgItemTextW(window,ID_PATH,(last.empty()?project.manifest:last).c_str());
        if(c && c->captureSkip>=Session::leadFrames)
            SetDlgItemInt(window,ID_LATENCY,((c->captureSkip-Session::leadFrames)*1000+rate/2)/rate,FALSE);
        std::wstring info=c?L"Клип "+c->id.substr(0,8)+L" · ["+std::to_wstring(c->start)+L", "+std::to_wstring(c->end())+
            L")\nНачало в исходнике "+std::to_wstring(c->offset)+L" · длина "+std::to_wstring(c->length)+L" кадров"
            :L"Щёлкните по клипу для выбора или по линейке для установки курсора.";
        SetDlgItemTextW(window,ID_INFO,info.c_str());
        InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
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
        int row=(r.bottom-ruler)/2;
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
            DrawTextW(dc,t.name.c_str(),-1,&label,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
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
            if(!app.busy() && (msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||msg==WM_MOUSEMOVE)) {
                RECT r;GetClientRect(h,&r);
                int x=short(LOWORD(l)),y=short(HIWORD(l));
                unsigned pos=app.atX(x,r.right);
                if(msg==WM_LBUTTONDOWN) {
                    if(y<ruler && x>=gutter) {
                        if((w&MK_SHIFT) && app.snapped(pos)>app.project.cursor) {app.project.rangeEnd=app.snapped(pos);app.syncTimeline();}
                        else app.setCursor(app.snapped(pos));
                    } else if(y>=ruler) {
                        auto lane=size_t((y-ruler)/std::max(1L,(r.bottom-ruler)/2));
                        if(lane>=app.project.tracks.size()) return 0;
                        bool changed=app.project.selected!=lane;
                        app.project.selected=lane;app.project.clipId.clear();
                        for(auto it=app.track().clips.rbegin();x>=gutter && it!=app.track().clips.rend();++it) {
                            if(pos<it->start || pos>=it->end()) continue;
                            app.project.clipId=it->id;app.oldStart=it->start;
                            app.dragX=x;app.dragFrame=pos;app.previewX=-1;
                            app.dragEdit=abs(x-app.xAt(it->start,r.right))<=4?Edit::Left:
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
    void controls() {
        bool busy = audio.recording() || audio.playing();
        auto en = [&](int id, bool enabled) { EnableWindow(GetDlgItem(window,id), enabled); };
        for (int id : {ID_INPUT, ID_OUTPUT, ID_NAME, ID_REFRESH, ID_TRACK, ID_SAVE, ID_NEW, ID_LOAD, ID_LATENCY}) en(id, !busy);
        en(ID_ARM, !busy && !audio.armed() && selection(ID_INPUT) >= 0 && GetWindowTextLengthW(GetDlgItem(window,ID_NAME)) > 0);
        en(ID_ADD,!busy && project.tracks.size()==1);
        en(ID_EXPORT,!busy && hasMusic());
        auto clip=project.selectedClip();
        en(ID_ALIGN,!busy && clip && clip->captureSkip);
        for(int id:{ID_CLIPS,ID_SNAP,ID_BAR,ID_CURSOR,ID_GO,ID_END,ID_CLEAR,ID_IMPORT,ID_ZIN,ID_ZOUT,ID_PREV,ID_NEXT}) en(id,!busy);
        for(int id:{ID_MOVE,ID_LEFT,ID_RIGHT,ID_SPLIT,ID_FADEIN,ID_FADEOUT,ID_FADEMS}) en(id,!busy && clip);
        en(ID_UNDO,!busy && project.canUndo());en(ID_REDO,!busy && project.canUndo(true));
        en(ID_RECORD, !busy && audio.armed() && selection(ID_OUTPUT)>=0);
        en(ID_STOP, busy);
        en(ID_PLAY, !busy && hasMusic() && selection(ID_OUTPUT) >= 0);
        en(ID_OPEN, !busy && !last.empty());
    }
    void arm() {
        const auto& ep = inputs.at(selection(ID_INPUT));
        audio.monitor(ep);
        track().input=ep.key();
        remember(L"Input", ep.key());
        say(L"Вход готов · " + ep.name + L" · " + audio.format(false));
    }
    void stop(bool resume, bool disconnected = false) {
        if (audio.recording()) {
            bool capped = audio.needsStop();
            last = project.finishTake(audio,project.selected,pendingId,skip);
            SetDlgItemTextW(window, ID_PATH, last.c_str());

            listTracks(); syncTimeline();
            if (resume && !disconnected) arm();
            say(disconnected ? L"Вход отключён. Полученная часть сохранена. Обновите устройства." :
                capped ? L"Достигнуто ограничение 30 минут. WAV сохранён." : L"WAV сохранён. Нажмите «Прослушать» или «Открыть WAV».");
        } else if (audio.playing()) {
            audio.stopPlaying(); tail = 0;
            say(L"Воспроизведение завершено.");
        }
    }
    void tick() {
        if (audio.captureLost()) {
            if (audio.recording()) stop(false, true);
            else { audio.disarm(); say(L"Вход отключён. Обновите устройства и выберите доступный вход."); }
            controls();
        }
        bool punchEnd=project.rangeEnd>project.cursor && GetTickCount64()-started>
            (uint64_t(skip)+project.rangeEnd-project.cursor)*1000/rate+200;
        if (audio.recording() && (audio.needsStop() || punchEnd)) { stop(true); controls(); }
        if (audio.playing() && audio.playbackEnded()) {
            if (!tail) tail = GetTickCount64();
            if (GetTickCount64() - tail > 200) { stop(false); controls(); }
        } else if (audio.playing() && audio.outputLost()) {
            audio.stopPlaying(); say(L"Выход отключён. Обновите устройства и выберите другой выход."); controls();
        }
        InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
        int peak = audio.readPeak();
        double db = peak ? 20.0 * std::log10(peak/32768.0) : -90;
        int level = static_cast<int>(std::clamp(db + 80.0, 0.0, 80.0) * 100.0/80.0);
        SendDlgItemMessageW(window, ID_METER, PBM_SETPOS, level, 0);
        std::wstring meter = peak ? std::to_wstring(static_cast<int>(std::round(db))) + L" dBFS" : L"—";
        if (audio.recording() && GetTickCount64()-started<1500) meter += L"   Отсчёт " + std::to_wstring(3-(GetTickCount64()-started)/500);
        else if (audio.recording()) meter += L"   •   " + std::to_wstring((GetTickCount64()-started)/1000) + L" с";
        SetDlgItemTextW(window, ID_PEAK, meter.c_str());
    }
public:
    explicit StudioWindow(Path file):initial(std::move(file)) {}
    INT_PTR handle(HWND h, UINT msg, WPARAM wp) {
        window = h;
        try {
            if (msg == WM_INITDIALOG) {
                try { project=initial.empty()?Project::create(projects):Project::open(initial); }
                catch (const std::exception& ex) {
                    MessageBoxW(h,wide(ex.what()).c_str(),L"MaxStudio",MB_ICONERROR);
                    EndDialog(h,1); return TRUE;
                }
                SetWindowTextW(h,L"MaxStudio " STUDIO_VERSION L" · Монтаж");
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
            if (msg == WM_TIMER) { tick(); return TRUE; }
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
                if (audio.recording() || audio.playing()) stop(false);
                project.save();
                KillTimer(h,1); EndDialog(h,0); return TRUE;
            }
            if (msg != WM_COMMAND) return FALSE;
            int id = LOWORD(wp), event = HIWORD(wp);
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
            if (id == ID_INPUT && event == CBN_SELCHANGE) {
                audio.disarm(); track().input=inputs.at(selection(ID_INPUT)).key(); say(L"Вход выбран. Нажмите «Подготовить» для проверки уровня.");
            } else if (id == ID_OUTPUT && event == CBN_SELCHANGE) {
                remember(L"Output", outputs.at(selection(ID_OUTPUT)).key());
            } else if (event == BN_CLICKED && IsWindowEnabled(GetDlgItem(h,id))) {
                switch (id) {
                case ID_ADD:
                    project.add(); showTrack(); project.save();
                    say(L"Выберите вход соло и нажмите «Подготовить»."); break;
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
                    auto path=choose(true,true); if(path.empty()) break;
                    project.exportMix(path); say(L"Стереомикс сохранён: "+path.wstring()); break;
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
                    auto path=choose(false,true);if(path.empty()) break;
                    project.importWave(path);showTrack();say(L"WAV добавлен на курсоре.");break;
                }
                case ID_REFRESH: refresh(); break;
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
                    auto pcm=project.mix(-1,project.cursor); if(pcm.empty()) throw std::runtime_error("No audio after cursor");
                    audio.play(std::move(pcm), output); started=GetTickCount64();tail = 0;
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
    return app ? app->handle(h,msg,wp) : FALSE;
}
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_PROGRESS_CLASS}; InitCommonControlsEx(&cc);
    try {
        int argc=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
        Path initial;
        if (args && argc==2) initial=std::filesystem::absolute(args[1]);
        if (args) LocalFree(args);
        StudioWindow app(initial);
        return DialogBoxParamW(instance, MAKEINTRESOURCEW(DIALOG_MAIN), nullptr, dialog, reinterpret_cast<LPARAM>(&app)) == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, studio::wide(e.what()).c_str(), L"MaxStudio", MB_ICONERROR);
        return 1;
    }
}

#include <algorithm>
#include "export-dialog.hpp"
#include "track-dialog.hpp"
#include "save-dialog.hpp"
#include "session.hpp"
#include "midi-input.hpp"
#include <commdlg.h>
#include "studio-ui.hpp"
#include "wave-preview.hpp"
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
    StudioUI ui;
    WavePreview waves;
    bool initialized=false,fresh=false;
    unsigned keyRow=0,keyStep=0;
    int gutter=210,ruler=30;
    bool manualZoom=false;
    int lastClientWidth=0;
    void layout(){
        if(!initialized)return;
        ui.arrange(project,editorTrack()!=nullptr,audio.armed()||midiArmed,fresh && !hasMusic(),fxIndex);
        RECT r{};GetClientRect(GetDlgItem(window,ID_TIMELINE),&r);
        gutter=std::min(ui.px(232),std::max(ui.px(130),int(r.right)/5));ruler=ui.px(32);
        RECT client;GetClientRect(window,&client);
        if(!manualZoom && client.right!=lastClientWidth && r.right>gutter)
            pageBars=std::clamp(int(std::lround(double(r.right-gutter)/ui.px(118))),1,64);
        lastClientWidth=client.right;
    }
    int rowHeight(int height) const {return std::max(1,std::min(ui.px(94),(height-ruler)/int(std::max<size_t>(1,project.tracks.size()))));}
    void panel(Lower target){
        if(ui.inspector){RECT r;GetClientRect(window,&r);if(r.right<=ui.px(1280)||r.bottom<ui.px(640))ui.inspector=false;}
        ui.lower=target;mixerVisible=target==Lower::Mixer || target==Lower::Effects;
        if(target==Lower::Audio && instrument() && project.selectedClip()){openEditor();return;}
        editorId.clear();midiLayout();controls();
    }
    void selectStrip(size_t index){
        if(project.selected==index)return;
        project.secondary.clear();project.selected=index;project.clipId=track().clips.empty()?L"":track().clips.front().id;fxIndex=0;showTrack();controls();
    }
    void projectMenu(){
        HMENU menu=CreatePopupMenu();
        for(auto [id,name]:{std::pair{ID_NEW,L"Новый проект"},{ID_LOAD,L"Открыть проект…  Ctrl+O"},{ID_SAVE,L"Сохранить проект\tCtrl+S"},{ID_SAVE_AS,L"Сохранить как…\tCtrl+Shift+S"}})
            AppendMenuW(menu,MF_STRING|(busy()?MF_GRAYED:0),id,name);
        RECT r;GetWindowRect(GetDlgItem(window,ID_PROJECT),&r);
        auto id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_LEFTALIGN,r.left,r.bottom,0,window,nullptr);
        DestroyMenu(menu);if(id)PostMessage(window,WM_COMMAND,id,0);
    }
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
    Path root=dataFolder(), drafts=root/L"Drafts", last;
    Project newDraft(){
        auto p=Project::create(drafts);p.draft=true;p.beginSession();
        remember(L"Draft",p.manifest.wstring());return p;
    }
    bool managedDraft(const Path& file) const {
        return validId(file.parent_path().filename().wstring()) && file.filename()==L"Studio.maxstudio" &&
            !_wcsicmp(file.parent_path().parent_path().c_str(),drafts.c_str());
    }
    Project startup(){
        Path file=initial.empty()?Path(preference(L"Draft")):initial;
        if(initial.empty() && (!managedDraft(file) || !std::filesystem::is_regular_file(file)))return newDraft();
        if(initial.empty()){
            auto lock=file;lock+=L".lock";
            if(GetFileAttributesW(lock.c_str())!=INVALID_FILE_ATTRIBUTES){
                HANDLE test=CreateFileW(lock.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
                if(test==INVALID_HANDLE_VALUE && GetLastError()==ERROR_SHARING_VIOLATION)return newDraft();
                if(test!=INVALID_HANDLE_VALUE)CloseHandle(test);
            }
        }
        return openProject(file);
    }
    Project openProject(const Path& file){
        auto p=Project::open(file,true);
        p.draft=managedDraft(file);
        if(p.draft)p.resumeDraft();
        return p;
    }
    bool saveCurrent(bool copy=false){
        if(busy() || midiRecording)return false;
        auto old=project.manifest;
        if(!copy && !project.draft)project.publish();
        else{
            if(!saveProjectDialog(window,project,preference(L"ProjectParent"),localProjectFolder(),project.draft))return false;
            remember(L"ProjectParent",project.manifest.parent_path().parent_path().wstring());
            if(preference(L"Draft")==old.wstring())remember(L"Draft",L"");
        }
        syncTimeline();say(L"Проект сохранён · "+project.manifest.wstring());return true;
    }
    void reportOpen(){
        if(project.recoveryFailed)
            say(L"Открыта сохранённая версия. Снимок восстановления прочитать не удалось.",true);
        else if(project.restored)say(L"Открыта копия для восстановления. Сохраните проект.");
        else say(L"Проект открыт.");
    }
    Path forwarded;
    bool switching=false;
    void switchProject(int action,Path file={}){
        if(switching || !IsWindowEnabled(window))return;
        if(audio.recording() || midiRecording){say(L"Идёт запись. Сначала нажмите «Стоп».");return;}
        if(busy() && action!=WM_CLOSE)return;
        if(busy())stop(false);
        switching=true;
        struct Reset {bool& flag;~Reset(){flag=false;}} guard{switching};
        std::optional<Project> next;
        // Pick and validate first. Cancellation cannot discard work or consume Undo.
        if(action==ID_LOAD){
            if(file.empty())file=choose(false,false);
            if(file.empty() || std::filesystem::equivalent(file,project.manifest))return;
            next=openProject(file);
        }
        if(project.dirty()){
            int answer=askSave(window,project.draft?L"Новый проект":project.manifest.stem().wstring());
            if(answer==IDOK){if(!saveCurrent())return;}
            else if(answer!=ID_DISCARD)return;
        }
        if(action==ID_NEW){
            next=Project::create(drafts);next->draft=true;next->beginSession();
        }
        if(project.dirty())project.discardSnapshot();
        if(project.draft && preference(L"Draft")==project.manifest.wstring())remember(L"Draft",L"");
        if(action==WM_CLOSE){KillTimer(window,1);DestroyWindow(window);return;}
        project=std::move(*next);
        if(project.draft)remember(L"Draft",project.manifest.wstring());
        fresh=action==ID_NEW;editorId.clear();pageStart=0;fxIndex=0;
        ui.inspector=ui.devices=false;ui.lower=Lower::Audio;mixerVisible=false;
        reveal(project.cursor);showTrack();controls();
        if(fresh)say(L"Новый проект.");else reportOpen();

    }
    Path localProjectFolder() const {
        std::error_code ec;
        PWSTR profile=nullptr;
        if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile,0,nullptr,&profile))){
            Path parent=Path(profile)/L"MaxStudio Projects";
            CoTaskMemFree(profile);
            std::filesystem::create_directory(parent,ec);
            if(!ec && std::filesystem::is_directory(parent,ec))return parent;
        }
        return root;
    }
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
        updating=true;SetDlgItemTextW(window,ID_NAME,name.c_str());updating=false;
        fill(ID_INPUT,inputs,track().input.empty()?preference(L"Input"):track().input);
        syncTimeline();
    }
    std::vector<Endpoint> inputs, outputs;
    ULONGLONG started = 0, tail = 0;
    static ULONGLONG afterPrime(ULONGLONG ms){
        return ms>Session::primeMs?ms-Session::primeMs:0;
    }
    ULONGLONG elapsedMs() const {
        auto ms=GetTickCount64()-started;
        return (audio.recording() || midiRecording)?afterPrime(ms):ms;
    }
    void say(const std::wstring& msg,bool priority=false) {
        bool warning=!priority && !ui.reason.empty() && msg.find(L"Ошибка")!=0;
        SetDlgItemTextW(window, ID_STATUS, warning?(ui.reason+L". Выберите выход.").c_str():msg.c_str());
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
    ULONGLONG checkedDevices=0;
    std::wstring chosenOutput,missingName;
    void enumerate(std::vector<Endpoint>& in,std::vector<Endpoint>& out){
        try{audio.devices(in,out);}
        catch(const std::exception&){in.clear();out.clear();}
        checkedDevices=GetTickCount64();
    }
    void outputState(){
        ui.reason=selection(ID_OUTPUT)>=0?L"":outputs.empty()?L"Нет доступного аудиовыхода":
            L"Выбранный аудиовыход недоступен";
    }
    void pollOutput(){
        if(busy() || !IsWindowEnabled(window) || GetTickCount64()-checkedDevices<1500 ||
            SendDlgItemMessageW(window,ID_OUTPUT,CB_GETDROPPEDSTATE,0,0))return;
        std::vector<Endpoint> in,out;enumerate(in,out);
        if(std::equal(out.begin(),out.end(),outputs.begin(),outputs.end(),[](auto& a,auto& b){
            return a.key()==b.key() && a.preferred==b.preferred && a.name==b.name;}))return;
        outputs=std::move(out);fill(ID_OUTPUT,outputs,chosenOutput);outputState();
        say(ui.reason.empty()?L"Аудиовыход доступен.":ui.reason);syncTimeline();controls();
    }
    void useOutput(int i){
        if(i<0 || i>=int(outputs.size()))return;
        auto& ep=outputs[i];chosenOutput=ep.key();missingName=ep.name;
        remember(L"Output",chosenOutput);remember(L"OutputName",missingName);
        SendDlgItemMessageW(window,ID_OUTPUT,CB_SETCURSEL,i,0);
        outputState();syncTimeline();say(L"Выход · "+ep.name);
    }
    void refresh() {
        chosenOutput=preference(L"Output");missingName=preference(L"OutputName");
        auto currentIn = selection(ID_INPUT);
        auto inputKey = currentIn >= 0 ? inputs.at(currentIn).key() : preference(L"Input");
        audio.disarm();
        enumerate(inputs,outputs);
        if (!project.tracks.empty() && !instrument() && !track().input.empty()) inputKey=track().input;
        fill(ID_INPUT, inputs, inputKey); fill(ID_OUTPUT, outputs, chosenOutput);outputState();layout();
        if (inputs.empty()) say(L"Входы не найдены. Подключите микрофон или Spark по USB и обновите устройства.");
        else if (selection(ID_INPUT) < 0) say(L"Прежний вход недоступен. Выберите доступный вход и нажмите «Подготовить».");
        else say(L"Выберите вход и нажмите «Подготовить», чтобы увидеть уровень.");
    }
    unsigned pageStart=0, pageBars=8;
    HWND dragWindow=nullptr,hoverWindow=nullptr;
    std::wstring dragId,hoverId;
    Edit hoverAction=Edit::Move;
    int dragX=0,scalePixels=1,dragLane=0;
    bool collapseOnClick=false;
    unsigned origin=0,prospective=0,scaleFrames=0,minimum=0,maximum=0;
    Edit dragEdit=Edit::Move;
    bool updating=false;

    bool busy() const { return audio.recording() || audio.playing(); }
    unsigned snapped(unsigned frame) const {
        if(!IsDlgButtonChecked(window,ID_SNAP)) return frame;
        return std::min(maxFrames,project.time.nearestBeat(frame));
    }
    int xAt(unsigned frame,int width) const {
        return gutter+int((int64_t(frame)-pageStart)*(width-gutter)/(pageBars*project.time.bar()));
    }
    unsigned atX(int x,int width) const {
        return unsigned(std::clamp<int64_t>(pageStart+int64_t(x-gutter)*pageBars*project.time.bar()/std::max(1,width-gutter),0,maxFrames));
    }
    void reveal(unsigned frame) {
        if(frame<pageStart || frame>=pageStart+pageBars*project.time.bar())
            pageStart=std::min(maxFrames-pageBars*project.time.bar(),project.time.bar(project.time.beatAt(frame)/project.time.numerator));
    }
    void commitTempo(){
        if(busy() || project.hasAudioClips())return;
        BOOL ok=FALSE;unsigned value=GetDlgItemInt(window,ID_TEMPO,&ok,FALSE);
        if(!ok || value<40 || value>240){
            SetDlgItemInt(window,ID_TEMPO,project.time.bpm,FALSE);
            say(L"Введите целое значение от 40 до 240 BPM.");return;
        }
        if(value==project.time.bpm)return;
        try{project.setTempo(value);}
        catch(...){SetDlgItemInt(window,ID_TEMPO,project.time.bpm,FALSE);throw;}
        pageStart=0;reveal(project.cursor);syncTimeline();controls();
        say(L"Темп проекта · "+std::to_wstring(value)+L" BPM");
    }
    void syncTimeline() {
        SetDlgItemInt(window,ID_TEMPO,project.time.bpm,FALSE);
        updating=true;
        SetDlgItemInt(window,ID_CURSOR,project.cursor,FALSE);
        updating=false;
        auto range=project.rangeEnd>project.cursor?L"До кадра "+std::to_wstring(project.rangeEnd):L"До нажатия «Стоп»";
        SetDlgItemTextW(window,ID_RANGE,range.c_str());
        auto combo=GetDlgItem(window,ID_CLIPS);
        SendMessageW(combo,CB_RESETCONTENT,0,0);
        for(auto& c:track().clips) {
            auto label=L"Такт "+std::to_wstring(1+project.time.beatAt(c.start)/project.time.numerator)+L" · кадр "+std::to_wstring(c.start)+L" · "+c.id.substr(0,6);
            auto index=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            if(c.id==project.clipId) SendMessageW(combo,CB_SETCURSEL,index,0);
        }
        const Clip* c=project.selectedClip();
        last=c && !instrument()?project.media(c->versionId()):Path{};
        SetDlgItemTextW(window,ID_PATH,(last.empty()?project.manifest:last).c_str());
        if(c && c->captureSkip && c->captureSkip>=c->captureLead)
            SetDlgItemInt(window,ID_LATENCY,((c->captureSkip-c->captureLead)*1000+rate/2)/rate,FALSE);
        std::wstring info=c?L"Клип "+c->id.substr(0,8)+L" · ["+std::to_wstring(c->start)+L", "+std::to_wstring(c->end())+
            L")\nНачало в исходнике "+std::to_wstring(c->offset)+L" · длина "+std::to_wstring(c->length)+L" кадров"
            :L"Щёлкните по клипу для выбора или по линейке для установки курсора.";
        SetDlgItemTextW(window,ID_INFO,info.c_str());
        auto position=[&](unsigned frame){
            wchar_t label[40]{};
            swprintf_s(label,L"%03u:%02u:%03u",1+project.time.beatAt(frame)/project.time.numerator,1+project.time.beatAt(frame)%project.time.numerator,project.time.tick(frame));
            return std::wstring(label);
        };
        auto bounds=c?L"Начало  "+position(c->start)+L"      Конец  "+position(c->end()):info;
        SetDlgItemTextW(window,ID_BOUNDS,bounds.c_str());
        auto source=instrument()?track().name:audio.armed()?track().name+L" · вход готов":L"Вход · "+track().name;
        SetDlgItemTextW(window,ID_SOURCE,ui.reason.empty()?source.c_str():L"Транспорт недоступен");
        SetDlgItemTextW(window,ID_COUNTIN,L"Отсчёт · 1 такт");
        midiLayout();InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
    }
    void setCursor(unsigned pos) {
        project.cursor=pos;
        if(project.rangeEnd<=pos) project.rangeEnd=0;
        reveal(pos);syncTimeline();controls();
    }
    struct ClipHit {
        const Clip* clip=nullptr;
        Edit action=Edit::Move;
    };
    Edit edgeAt(int x,int left,int right) const {
        // The middle third stays available for moving even when the clip is narrow.
        int inside=std::min(ui.px(10),std::max(0,(right-left-1)/3));
        if(x<=left+inside)return Edit::Left;
        if(x>=right-inside)return Edit::Right;
        return Edit::Move;
    }
    ClipHit hitTimeline(int x,int y,RECT r) const {
        if(y<ruler || x<gutter || x>=r.right)return {};
        size_t lane=(y-ruler)/rowHeight(r.bottom);
        if(lane>=project.tracks.size())return {};
        const auto& t=project.tracks[lane];
        ClipHit nearby{};
        int distance=ui.px(10)+1;
        if(lane==project.selected){
            if(auto* c=project.selectedClip()){
                int left=xAt(c->start,r.right),right=std::max(left+1,xAt(c->end(),r.right));
                if(x==left || x==right)return {c,x==left?Edit::Left:Edit::Right};
            }
        }
        for(auto it=t.clips.rbegin();it!=t.clips.rend();++it){
            const auto& c=*it;
            if(c.end()<=pageStart || c.start>=pageStart+pageBars*project.time.bar())continue;
            int left=xAt(c.start,r.right),right=std::max(left+1,xAt(c.end(),r.right));
            if(x>=left && x<right)return {&c,edgeAt(x,left,right)};
            {
                int d=std::min(abs(x-left),abs(x-right));
                if(d<distance){nearby={&c,x<left?Edit::Left:Edit::Right};distance=d;}
            }
        }
        return nearby;
    }
    void repaintGesture(){
        InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
        InvalidateRect(GetDlgItem(window,ID_PREVIEW),nullptr,FALSE);
    }
    void hover(HWND h,ClipHit hit){
        auto next=hit.clip && hit.action!=Edit::Move?hit.clip->id:L"";
        if(hoverId!=next || hoverAction!=hit.action || hoverWindow!=h){
            hoverId=next;hoverAction=hit.action;hoverWindow=h;repaintGesture();
        }
        TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);
        SetCursor(LoadCursor(nullptr,hit.action==Edit::Move?IDC_ARROW:IDC_SIZEWE));
    }
    int64_t sourceFrames(const Clip& c){
        auto env=waves.get(project.media(c.versionId()));
        return env && env->frames?env->frames:c.offset+c.length;
    }
    void startGesture(HWND h,int x,const Clip& c,Edit action,unsigned frames,int pixels){
        dragLane=int(project.selected);dragWindow=h;dragX=x;dragEdit=action;dragId=c.id;
        origin=action==Edit::Right?c.end():c.start;prospective=origin;
        scaleFrames=frames;scalePixels=std::max(1,pixels);minimum=0;maximum=maxFrames-c.length;
        if(action==Edit::Left){
            minimum=instrument()?c.start:(c.start>c.offset?c.start-c.offset:0);maximum=c.end()-1;
        }else if(action==Edit::Right){
            minimum=c.start+1;
            maximum=instrument()?c.end():unsigned(std::min<int64_t>(maxFrames,int64_t(c.start)+sourceFrames(c)-c.offset));
        }
        SetCapture(h);
        SetCursor(LoadCursor(nullptr,action==Edit::Move?IDC_SIZEALL:IDC_SIZEWE));
    }
    void updateGesture(int x){
        if(x==dragX){prospective=origin;return;}
        auto delta=std::llround(double(x-dragX)*scaleFrames/scalePixels);
        auto candidate=unsigned(std::clamp<int64_t>(int64_t(origin)+delta,0,maxFrames));
        prospective=std::clamp(snapped(candidate),minimum,maximum);
    }
    void finishGesture(int x){
        updateGesture(x);
        auto c=project.selectedClip();
        int lanes=dragLane-int(project.selected);
        bool commit=!busy() && c && c->id==dragId && (prospective!=origin || (dragEdit==Edit::Move && lanes));
        auto action=dragEdit;auto position=prospective;
        dragWindow=nullptr;dragId.clear();ReleaseCapture();
        if(commit && action==Edit::Move){
            project.arrangeClips(ClipCommand::Move,lanes,int64_t(position)-origin);if(lanes)showTrack();
        }else if(commit)project.edit(action,position);
        else if(collapseOnClick && x==dragX)project.secondary.clear();
        collapseOnClick=false;
        syncTimeline();controls();repaintGesture();
    }
    void handles(HDC dc,RECT box,const Clip& c,HWND surface,bool leftVisible,bool rightVisible){
        int width=std::min(ui.px(8),std::max(1,int(box.right-box.left)/3));
        for(auto action:{Edit::Left,Edit::Right}){
            if((action==Edit::Left && !leftVisible) || (action==Edit::Right && !rightVisible))continue;
            bool hot=(dragWindow && dragId==c.id && dragEdit==action) ||
                     (hoverWindow==surface && hoverId==c.id && hoverAction==action);
            RECT handle=box;
            if(action==Edit::Left)handle.right=handle.left+width;else handle.left=handle.right-width;
            ink::fill(dc,handle,hot?ink::text:ink::mint);
            if(width>=ui.px(4) && box.bottom-box.top>=ui.px(14)){
                int x=(handle.left+handle.right)/2,y=(box.top+box.bottom)/2;
                ink::fill(dc,{x,y-ui.px(5),x+ui.px(1),y+ui.px(5)},ink::canvas);
            }
        }
    }
    LRESULT waveMessage(HWND h,UINT msg,WPARAM w,LPARAM l){
        const auto* c=project.selectedClip();
        RECT r;GetClientRect(h,&r);
        if(!c || instrument() || !r.right)return DefSubclassProc(h,msg,w,l);
        unsigned total=unsigned(sourceFrames(*c));
        int inset=std::min(ui.px(8),int(r.right)/4);
        int pixels=std::max(1,int(r.right)-2*inset);
        auto xOf=[&](int64_t offset){return inset+int(offset*pixels/total);};
        int left=xOf(c->offset),right=xOf(c->offset+c->length);
        int x=short(LOWORD(l));
        if(msg==WM_PAINT){
            PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);
            ink::fill(dc,r,ink::panel);
            if(dragWindow && dragId==c->id){
                if(dragEdit==Edit::Left)left=xOf(int64_t(c->offset)+prospective-c->start);
                if(dragEdit==Edit::Right)right=xOf(int64_t(c->offset)+prospective-c->start);
            }
            RECT box{left,0,std::max(left+1,right),r.bottom};ink::fill(dc,box,RGB(33,77,71));
            auto peaks=waves.get(project.media(c->versionId()));
            int mid=r.bottom/2,step=ui.px(4);
            for(int i=inset;peaks && i<inset+pixels;i+=step){
                auto value=peaks->atFrame(int64_t(i-inset)*total/pixels,1+uint64_t(step)*total/pixels);
                int half=std::max(1,int((mid-2)*std::sqrt(double(value)/32768)));
                ink::fill(dc,{i,mid-half,i+ui.px(2),mid+half},i>=left && i<right?ink::mint:ink::line);
            }
            handles(dc,box,*c,h,true,true);EndPaint(h,&ps);return 0;
        }
        if(msg==WM_CAPTURECHANGED || msg==WM_CANCELMODE){
            if(dragWindow==h){dragWindow=nullptr;dragId.clear();if(GetCapture()==h)ReleaseCapture();repaintGesture();}
        }
        if(msg==WM_MOUSELEAVE){if(hoverWindow==h){hoverWindow=nullptr;hoverId.clear();repaintGesture();}return 0;}
        if(busy())return DefSubclassProc(h,msg,w,l);
        if(dragWindow==h && msg==WM_MOUSEMOVE){updateGesture(x);repaintGesture();return 0;}
        if(dragWindow==h && msg==WM_LBUTTONUP){finishGesture(x);return 0;}
        if(msg==WM_SETCURSOR){if(dragWindow==h || (hoverWindow==h && !hoverId.empty())){SetCursor(LoadCursor(nullptr,IDC_SIZEWE));return TRUE;}}
        if(msg==WM_MOUSEMOVE || msg==WM_LBUTTONDOWN){
            Edit action=edgeAt(x,left,right);
            if(x<left-ui.px(10) || x>right+ui.px(10))action=Edit::Move;
            hover(h,{c,action});
            if(msg==WM_LBUTTONDOWN && action!=Edit::Move)startGesture(h,x,*c,action,total,pixels);
            return 0;
        }
        return DefSubclassProc(h,msg,w,l);
    }
    static LRESULT CALLBACK previewProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        auto& app=*reinterpret_cast<StudioWindow*>(data);
        try{return app.waveMessage(h,msg,w,l);}
        catch(const std::exception& e){app.say(wide(e.what()));return 0;}
    }
    void paintTimeline(HWND h) {
        PAINTSTRUCT ps;auto target=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
        auto dc=CreateCompatibleDC(target);auto bitmap=CreateCompatibleBitmap(target,std::max<LONG>(1,r.right),std::max<LONG>(1,r.bottom));
        auto oldBitmap=SelectObject(dc,bitmap);
        auto font=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0)));
        SetBkMode(dc,TRANSPARENT);
        auto fill=[&](RECT area,COLORREF color){auto brush=CreateSolidBrush(color);FillRect(dc,&area,brush);DeleteObject(brush);};
        fill(r,ink::canvas);fill({0,0,r.right,ruler},ink::panel);
        ink::label(dc,{ui.px(12),0,gutter,ruler},L"ДОРОЖКИ",ink::muted);
        SetTextColor(dc,ink::muted);
        int row=rowHeight(r.bottom);
        if(project.rangeEnd>project.cursor)
            fill({std::max(gutter,xAt(project.cursor,r.right)),0,xAt(project.rangeEnd,r.right),r.bottom},RGB(25,34,38));
        for(unsigned b=0;b<=pageBars;++b) {
            unsigned bar=project.time.beatAt(pageStart)/project.time.numerator+b;auto frame=project.time.bar(bar);int x=xAt(frame,r.right);
            fill({x,0,x+1,r.bottom},ink::line);
            if(pageBars<=16 || b%(pageBars/16)==0) {
                auto text=std::to_wstring(bar+1);
                TextOutW(dc,x+3,2,text.c_str(),int(text.size()));
            }
            if(pageBars<=16) for(unsigned beat=1;beat<project.time.numerator;++beat) {
                int bx=xAt(project.time.beat(bar*project.time.numerator+beat),r.right);
                fill({bx,ruler,bx+1,r.bottom},RGB(34,39,47));
            }
        }
        for(size_t i=0;i<project.tracks.size();++i) {
            int top=ruler+int(i)*row;
            auto& t=project.tracks[i];
            bool selected=i==project.selected;
            fill({0,top,gutter,top+row-1},selected?RGB(38,49,57):ink::panel);
            RECT label={ui.px(12),top+1,gutter-ui.px(row>=ui.px(63)?35:110),top+std::min(row,ui.px(29))};
            auto caption=std::to_wstring(i+1)+L"   "+t.name;
            ink::label(dc,label,caption,ink::text);
            if(row>=ui.px(44)){
                RECT detail={label.left,label.bottom,label.right,top+row-2};
                std::wstring value=t.kind==Instrument::Audio?L"Audio":L"MIDI";
                for(const auto& ep:inputs)if(t.kind==Instrument::Audio && ep.key()==t.input)value=ep.name;
                if(row<ui.px(63))value+=L" · "+std::to_wstring(t.channel.db)+L" дБ";
                if(row>=ui.px(63)){
                    detail.top=top+ui.px(20);detail.bottom=top+row-ui.px(26);
                    std::wstring pan=t.channel.pan==0?L"C":(t.channel.pan<0?L"L ":L"R ")+std::to_wstring(std::abs(t.channel.pan));
                    ink::label(dc,{ui.px(94),top+row-ui.px(28),gutter,top+row-2},std::to_wstring(t.channel.db)+L" дБ · "+pan,ink::muted);
                }
                ink::label(dc,detail,value,ink::muted);
            }
            for(auto& c:t.clips) {
                if(c.end()<=pageStart || c.start>=pageStart+pageBars*project.time.bar()) continue;
                RECT box={std::max(gutter,xAt(c.start,r.right)),top+3,std::min<int>(r.right,std::max(xAt(c.start,r.right)+1,xAt(c.end(),r.right))),top+row-3};
                auto accent=t.kind==Instrument::Drums?ink::drum:t.kind==Instrument::Audio?ink::mint:ink::keys;
                bool audioClip=t.kind==Instrument::Audio;
                box.top+=std::min<LONG>(ui.px(5),row/10);box.bottom-=std::min<LONG>(ui.px(4),row/10);
                bool empty=!audioClip && c.notes.empty();
                auto bg=empty?ink::control:audioClip?(c.id==project.clipId?RGB(33,77,71):ink::panel):accent;
                auto pen=CreatePen(PS_SOLID,1,audioClip && c.id!=project.clipId?RGB(105,171,234):bg);
                auto oldPen=SelectObject(dc,pen),oldBrush=SelectObject(dc,ink::brush(bg));
                RoundRect(dc,box.left,box.top,box.right,box.bottom,ui.px(9),ui.px(9));
                SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(pen);
                RECT title=box;title.left+=ui.px(audioClip && c.id==project.clipId?13:7);title.bottom=std::min(box.bottom,box.top+std::min<LONG>(ui.px(22),(box.bottom-box.top)*2/3));
                ink::label(dc,title,empty?L"Пустой клип":t.name+(audioClip?L" · аудио":L" · MIDI"),audioClip || empty?ink::text:ink::canvas);
                RECT content=box;content.top=title.bottom;InflateRect(&content,-2,-2);
                if(content.bottom>content.top){
                    if(audioClip){
                        auto peaks=waves.get(project.media(c.versionId()));
                        if(peaks)for(int x=content.left;x<content.right;x+=ui.px(4)){
                            int64_t frame=int64_t(atX(x,r.right))-c.start+c.offset;
                            int amp=peaks->atFrame(frame,atX(x+ui.px(4),r.right)-atX(x,r.right));
                            int mid=(content.top+content.bottom)/2,h=std::max(1,int((content.bottom-content.top)*.5*std::sqrt(double(amp)/32768)));
                            fill({x,mid-h,x+ui.px(2),mid+h},accent);
                        }
                    }else for(auto& n:c.notes){
                        auto nx=xAt(c.start+n.start,r.right),end=xAt(c.start+n.start+n.length,r.right);
                        int y=content.top+(23-int(n.pitch)%24)*(content.bottom-content.top-2)/24;
                        if(end>=content.left && nx<content.right)
                            fill({std::max<LONG>(nx,content.left),y,std::min<LONG>(content.right,std::max(nx+2,end)),y+2},ink::canvas);
                    }
                }
                if(project.marked(c.id)){
                    RECT border=box;
                    for(int k=0;k<ui.px(2);++k){FrameRect(dc,&border,ink::brush(audioClip?ink::mint:ink::text));InflateRect(&border,-1,-1);}
                }
                if(c.id==project.clipId || hoverId==c.id)
                    handles(dc,box,c,h,c.start>=pageStart,c.end()<=pageStart+pageBars*project.time.bar());
            }
        }
        unsigned head=project.cursor;
        if(busy()) {
            auto elapsed=elapsedMs();
            auto countIn=(audio.recording() || midiRecording)?project.time.countMs():0u;
            if(elapsed>countIn) head+=unsigned(std::min<ULONGLONG>(maxFrames-head,(elapsed-countIn)*rate/1000));
        }
        auto x=xAt(head,r.right);
        if(x>=gutter) fill({x,0,x+2,r.bottom},RGB(255,204,96));
        if(dragWindow){
            auto c=project.selectedClip();
            if(c && c->id==dragId){
                unsigned first=dragEdit==Edit::Right?c->start:prospective;
                unsigned end=dragEdit==Edit::Left?c->end():dragEdit==Edit::Move?first+c->length:prospective;
                int top=ruler+dragLane*row;
                RECT outline{std::max(gutter,xAt(first,r.right)),top+ui.px(5),
                             std::min<int>(r.right,xAt(end,r.right)),top+row-ui.px(5)};
                for(int i=0;i<ui.px(2);++i){FrameRect(dc,&outline,ink::brush(ink::text));InflateRect(&outline,-1,-1);}
                int edge=xAt(prospective,r.right);
                if(edge>=gutter)fill({edge,top,edge+ui.px(3),top+row},ink::mint);
            }
        }
        if(GetFocus()==h)FrameRect(dc,&r,ink::brush(ink::mint));
        SelectObject(dc,font);BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
        SelectObject(dc,oldBitmap);DeleteObject(bitmap);DeleteDC(dc);EndPaint(h,&ps);
    }
    void focusMember(size_t lane,const std::wstring& id){
        if(id==project.clipId)return;
        project.secondary.erase(id);
        if(!project.clipId.empty())project.secondary.insert(project.clipId);
        project.selected=lane;project.clipId=id;
    }
    void clipAction(ClipCommand command){
        auto oldLane=project.selected;
        project.arrangeClips(command);
        if(command!=ClipCommand::Copy){
            if(auto* c=project.selectedClip())reveal(c->start);
            if(project.selected!=oldLane)showTrack();else syncTimeline();
            controls();
        }
        if(command==ClipCommand::Copy)say(L"Клипы скопированы.");
    }
    void trackMenu(size_t lane,POINT screen){
        if(busy() || midiRecording || dragWindow || project.emptyStudio || lane>=project.tracks.size())return;
        HWND timeline=GetDlgItem(window,ID_TIMELINE);
        SetFocus(timeline);
        if(screen.x==-1 && screen.y==-1){
            RECT r{};GetWindowRect(GetDlgItem(window,ID_TRACK_MENU+int(lane)),&r);
            screen={r.left,r.bottom};
        }
        HMENU menu=CreatePopupMenu();
        auto entry=[&](TrackEdit command,const wchar_t* label,bool enabled=true){
            AppendMenuW(menu,MF_STRING|(enabled?MF_ENABLED:MF_GRAYED),1+int(command),label);
        };
        entry(TrackEdit::Rename,L"Переименовать…");
        entry(TrackEdit::Duplicate,project.tracks.size()<8?L"Дублировать дорожку":L"Дублировать (максимум 8 дорожек)",project.tracks.size()<8);
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        entry(TrackEdit::Up,L"Переместить выше",lane>0);
        entry(TrackEdit::Down,L"Переместить ниже",lane+1<project.tracks.size());
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        entry(TrackEdit::Erase,L"Удалить дорожку…");
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,screen.x,screen.y,0,window,nullptr);
        DestroyMenu(menu);
        if(!choice)return;
        auto command=TrackEdit(choice-1);
        auto name=project.tracks.at(lane).name;
        if(command==TrackEdit::Rename){
            auto result=renameTrack(window,name);
            if(!result)return;
            name=*result;
        }else if(command==TrackEdit::Erase){
            auto question=L"Удалить дорожку «"+name+L"» вместе с клипами и эффектами?\n\nИсходные файлы останутся в папке проекта. До закрытия проекта удаление можно отменить через Ctrl+Z.";
            if(MessageBoxW(window,question.c_str(),L"Удалить дорожку",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
        }
        auto previous=track().id;
        project.editTrack(lane,command,name);
        if(project.emptyStudio){ui.inspector=false;ui.devices=false;}
        if(previous!=track().id){
            editorId.clear();gridPage=0;fxIndex=0;
            if(!mixerVisible)ui.lower=Lower::Audio;
        }
        if(!editorTrack())editorId.clear();
        if(previous==track().id){
            listTracks();
            if(command==TrackEdit::Rename && lane==project.selected){
                updating=true;SetDlgItemTextW(window,ID_NAME,track().name.c_str());updating=false;
            }
            syncTimeline();
        }else showTrack();
        controls();
        SetFocus(GetDlgItem(window,project.emptyStudio?ID_ADD:ID_TIMELINE));
        say(command==TrackEdit::Erase?L"Дорожка удалена. Ctrl+Z восстановит её вместе с клипами.":
            command==TrackEdit::Duplicate?L"Создана независимая копия дорожки.":command==TrackEdit::Rename?
            L"Дорожка переименована.":L"Порядок дорожек изменён.");
    }
    void clipMenu(HWND h,POINT screen){
        RECT r;GetClientRect(h,&r);
        bool keyboard=screen.x==-1 && screen.y==-1;
        if(keyboard){
            auto c=project.selectedClip();
            screen={c?std::clamp(xAt(c->start,r.right),gutter,int(r.right)-1):gutter,ruler+int(project.selected)*rowHeight(r.bottom)+12};
            ClientToScreen(h,&screen);
        }else{
            POINT at=screen;ScreenToClient(h,&at);
            if(at.y<ruler)return;
            size_t lane=(at.y-ruler)/rowHeight(r.bottom);
            if(lane>=project.tracks.size())return;
            if(at.x<gutter){trackMenu(lane,screen);return;}
            auto hit=hitTimeline(at.x,at.y,r);
            auto oldLane=project.selected;
            if(!hit.clip || !project.marked(hit.clip->id))project.selectClip(lane,hit.clip?hit.clip->id:L"");
            if(oldLane!=project.selected)showTrack();else syncTimeline();
            controls();
        }
        SetFocus(h);UpdateWindow(h);
        HMENU menu=CreatePopupMenu();
        struct Entry {ClipCommand command;const wchar_t* label;};
        const Entry entries[]={
            {ClipCommand::Copy,L"Копировать\tCtrl+C"},{ClipCommand::Cut,L"Вырезать\tCtrl+X"},
            {ClipCommand::Paste,L"Вставить у курсора\tCtrl+V"},{ClipCommand::Duplicate,L"Дублировать\tCtrl+D"},
            {ClipCommand::Split,L"Разделить у курсора\tCtrl+B"},{ClipCommand::Erase,L"Удалить\tDelete"}};
        for(const auto& entry:entries){
            if(entry.command==ClipCommand::Duplicate)AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            auto reason=project.clipError(entry.command);std::wstring label=entry.label;
            if(!reason.empty())label+=L"  ("+wide(reason.c_str())+L")";
            AppendMenuW(menu,MF_STRING|(reason.empty()?MF_ENABLED:MF_GRAYED),1+int(entry.command),label.c_str());
        }
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING|(project.canUndo()?MF_ENABLED:MF_GRAYED),20,L"Отменить\tCtrl+Z");
        AppendMenuW(menu,MF_STRING|(project.canUndo(true)?MF_ENABLED:MF_GRAYED),21,L"Повторить\tCtrl+Y");
        auto choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,screen.x,screen.y,0,h,nullptr);
        DestroyMenu(menu);
        if(choice==20 || choice==21)SendMessageW(window,WM_COMMAND,choice==20?ID_UNDO:ID_REDO,0);
        else if(choice)clipAction(ClipCommand(choice-1));
    }
    static LRESULT CALLBACK timelineProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto& app=*reinterpret_cast<StudioWindow*>(data);
        try {
            if(msg==WM_PAINT){app.paintTimeline(h);return 0;}
            if(msg==WM_CONTEXTMENU && !app.busy() && !app.midiRecording){
                if(l==LPARAM(-1) && !app.project.selectedClip()){app.trackMenu(app.project.selected,{-1,-1});return 0;}
                app.clipMenu(h,{short(LOWORD(l)),short(HIWORD(l))});return 0;
            }
            if(msg==WM_GETDLGCODE)return DLGC_WANTARROWS|((w==VK_RETURN)?DLGC_WANTMESSAGE:0);
            if(msg==WM_KEYDOWN && !app.busy()){
                if(w==VK_RETURN){app.openEditor();return 0;}
                if(w==VK_UP || w==VK_DOWN){
                    auto index=std::clamp<int>(int(app.project.selected)+(w==VK_UP?-1:1),0,int(app.project.tracks.size())-1);
                    app.project.secondary.clear();app.project.selected=index;app.project.clipId=app.track().clips.empty()?L"":app.track().clips.front().id;
                    app.showTrack();app.controls();return 0;
                }
                if(w==VK_LEFT || w==VK_RIGHT){
                    unsigned step=GetKeyState(VK_SHIFT)<0?1:app.project.time.beat();
                    app.setCursor(unsigned(std::clamp<int64_t>(int64_t(app.project.cursor)+(w==VK_LEFT?-int(step):int(step)),0,maxFrames)));return 0;
                }
            }
            if(msg==WM_LBUTTONDBLCLK && !app.busy()){
                // A double-click normally follows the first down/up selection.
                if(app.project.selectedClip()){app.openEditor();SetFocus(GetDlgItem(app.window,app.instrument()?ID_GRID:app.ui.clipDetails?ID_CURSOR:ID_DETAILS));}
                return 0;
            }
            if(msg==WM_CAPTURECHANGED || msg==WM_CANCELMODE || (msg==WM_KEYDOWN && w==VK_ESCAPE)){
                if(app.dragWindow==h){
                    app.dragWindow=nullptr;app.dragId.clear();
                    if(GetCapture()==h)ReleaseCapture();
                    app.repaintGesture();
                }
            }
            if(msg==WM_MOUSELEAVE){
                if(app.hoverWindow==h){app.hoverWindow=nullptr;app.hoverId.clear();app.repaintGesture();}
                return 0;
            }
            if(msg==WM_SETCURSOR && !app.busy()){
                if(app.dragWindow==h || (app.hoverWindow==h && !app.hoverId.empty())){
                    SetCursor(LoadCursor(nullptr,app.dragWindow==h && app.dragEdit==Edit::Move?IDC_SIZEALL:IDC_SIZEWE));
                    return TRUE;
                }
            }
            if(!app.busy() && (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP || msg==WM_MOUSEMOVE)){
                RECT r;GetClientRect(h,&r);
                int x=short(LOWORD(l)),y=short(HIWORD(l));
                if(app.dragWindow==h && app.dragEdit==Edit::Move)
                    app.dragLane=y<app.ruler?-1:(y-app.ruler)/app.rowHeight(r.bottom);
                if(app.dragWindow==h && msg==WM_LBUTTONUP){app.finishGesture(x);return 0;}
                if(app.dragWindow==h && msg==WM_MOUSEMOVE){app.updateGesture(x);app.repaintGesture();return 0;}
                auto hit=app.hitTimeline(x,y,r);
                if(msg==WM_MOUSEMOVE){app.hover(h,hit);return 0;}
                if(msg==WM_LBUTTONDOWN){
                    SetFocus(h);
                    if(y<app.ruler && x>=app.gutter){
                        unsigned pos=app.snapped(app.atX(x,r.right));
                        if((w&MK_SHIFT) && pos>app.project.cursor){app.project.rangeEnd=pos;app.syncTimeline();}
                        else app.setCursor(pos);
                    }else if(y>=app.ruler){
                        size_t lane=(y-app.ruler)/app.rowHeight(r.bottom);
                        if(lane>=app.project.tracks.size())return 0;
                        auto oldLane=app.project.selected;
                        app.collapseOnClick=false;
                        if(w&MK_CONTROL){
                            if(hit.clip)app.project.selectClip(lane,hit.clip->id,true);
                        }else{
                            if(hit.clip && app.project.marked(hit.clip->id)){
                                app.focusMember(lane,hit.clip->id);
                                app.collapseOnClick=!app.project.secondary.empty();
                            }else app.project.selectClip(lane,hit.clip?hit.clip->id:L"");
                            if(hit.clip)app.startGesture(h,x,*hit.clip,hit.action,app.pageBars*app.project.time.bar(),r.right-app.gutter);
                        }
                        if(oldLane!=app.project.selected)app.showTrack();else app.syncTimeline();
                        app.controls();
                    }
                }
                return 0;
            }
        } catch(const std::exception& e){app.say(wide(e.what()));app.syncTimeline();app.controls();}
        return DefSubclassProc(h,msg,w,l);
    }
    bool instrument() const {return project.tracks.at(project.selected).kind!=Instrument::Audio;}
    bool editorVisible() const {return !editorId.empty() && project.selectedClip() && editorId==project.clipId && instrument();}
    unsigned midiTime() const {
        auto frames=elapsedMs()*rate/1000;
        return frames<project.time.bar()?0:unsigned(std::min<ULONGLONG>(midiLimit,frames-project.time.bar()));
    }
    unsigned number(int id,unsigned maximum,unsigned minimum=1) {
        BOOL valid;auto n=GetDlgItemInt(window,id,&valid,FALSE);
        if(!valid || n<minimum || n>maximum)throw std::runtime_error("Value outside allowed range");
        return n;
    }
    unsigned stepFrame(unsigned step) const {return project.time.step(step);}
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
        for(int id:{ID_CHANNELS,ID_DB,ID_PAN,ID_MUTE,ID_SOLO})EnableWindow(GetDlgItem(window,id),active);
        EnableWindow(GetDlgItem(window,ID_FXADD),active && c.fx.size()<8);
        for(int id:{ID_CHAIN,ID_BYPASS,ID_PARAM,ID_FXDEL,ID_FX_A,ID_FX_B})EnableWindow(GetDlgItem(window,id),active && fx);
        EnableWindow(GetDlgItem(window,ID_FXRESET),active && fx);
        EnableWindow(GetDlgItem(window,ID_FXUP),active && fx && fxIndex>0);
        EnableWindow(GetDlgItem(window,ID_FXDOWN),active && fx && fxIndex+1<c.fx.size());
    }
    void mixerLayout(){

        SetDlgItemTextW(window,ID_MIXER,L"Mixer");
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
        for(auto& fx:c.fx)chain.push_back(std::to_wstring(chain.size()+1)+L". "+fxName(fx.type)+(fx.bankB?L" · B":L" · A")+(fx.bypass?L" · Bypass":L" · Включён"));
        fxIndex=c.fx.empty()?0:std::min(fxIndex,c.fx.size()-1);
        combo(ID_CHAIN,chain,c.fx.empty()?-1:int(fxIndex));
        if(!c.fx.empty()){
            auto& f=c.fx[fxIndex];CheckDlgButton(window,ID_BYPASS,f.bypass);
            auto [lo,hi]=limits(f.type);numeric(ID_PARAM,lo,hi,f.amount[f.bankB]);
            SetDlgItemTextW(window,ID_PARAMLABEL,f.type==Effect::EQ?L"Верхние частоты, дБ":f.type==Effect::Delay?L"Эхо 250 мс, %":L"Порог 4:1, дБFS");
        }else{
            SetDlgItemTextW(window,ID_PARAMLABEL,L"");SendDlgItemMessage(window,ID_PARAM,CB_RESETCONTENT,0,0);
            CheckDlgButton(window,ID_BYPASS,FALSE);
        }
        mixerControls();
    }
    void applyChannel(size_t index,const Channel& channel){
        project.setChannel(index,channel);
        if(liveMix)liveMix->channel(index,channel);
        mixerLayout();layout();controls();
        InvalidateRect(GetDlgItem(window,ID_TIMELINE),nullptr,FALSE);
    }
    bool trackCommand(int id,int event){
        if(event!=BN_CLICKED || !IsWindowEnabled(GetDlgItem(window,id)))return false;
        if(id>=ID_HEADER_ARM && id<ID_HEADER_ARM+8){
            size_t index=id-ID_HEADER_ARM;
            if(index>=project.tracks.size() || busy() || midiRecording)return true;
            bool disarm=index==project.selected && (midiArmed || audio.armed());
            selectStrip(index);
            if(disarm){audio.disarm();midiArmed=false;say(L"Подготовка снята.");}
            else if(IsWindowEnabled(GetDlgItem(window,ID_ARM)))arm();
            else{ui.inspector=true;ui.devices=false;say(L"Выберите доступный вход и нажмите «Подготовить».");}
            syncTimeline();controls();return true;
        }
        size_t index=project.selected;
        bool mute=id==ID_INSPECT_MUTE;
        if(id!=ID_INSPECT_MUTE && id!=ID_INSPECT_SOLO){
            if(id<ID_HEADER_MUTE || id>=ID_CARD_PAN)return false;
            index=(id-ID_HEADER_MUTE)%8;
            mute=id<ID_HEADER_SOLO || (id>=ID_CARD_MUTE && id<ID_CARD_SOLO);
        }
        if(index>=project.tracks.size())return false;
        auto channel=project.tracks[index].channel;
        if(mute)channel.mute=!channel.mute;else channel.solo=!channel.solo;
        applyChannel(index,channel);return true;
    }
    bool mixCommand(int id,int event) {
        if(id==ID_MIXER && event==BN_CLICKED){
            panel(Lower::Mixer);return true;
        }
        if((id==ID_FX_A || id==ID_FX_B) && event==BN_CLICKED && IsWindowEnabled(GetDlgItem(window,id))){
            Channel c=track().channel;
            auto& slot=c.fx.at(fxIndex);
            if(slot.bankB!=(id==ID_FX_B)){slot.bankB=id==ID_FX_B;applyChannel(project.selected,c);}
            return true;
        }
        if(id==ID_FXRESET && event==BN_CLICKED && IsWindowEnabled(GetDlgItem(window,id))){
            Channel c=track().channel;auto& slot=c.fx.at(fxIndex);
            slot.amount[slot.bankB]=defaultSlot(slot.type).amount[slot.bankB];
            applyChannel(project.selected,c);return true;
        }
        if(!mixerVisible || id<ID_CHANNELS || id>ID_PARAM || !IsWindowEnabled(GetDlgItem(window,id)))return false;
        if(id==ID_CHANNELS && event==LBN_SELCHANGE){
            project.selected=size_t(SendDlgItemMessage(window,id,LB_GETCURSEL,0,0));
            project.secondary.clear();project.clipId=track().clips.empty()?L"":track().clips.back().id;fxIndex=0;showTrack();controls();return true;
        }
        bool button=id==ID_MUTE || id==ID_SOLO || id==ID_BYPASS || id==ID_FXADD || id==ID_FXDEL || id==ID_FXUP || id==ID_FXDOWN;
        if(event!=(button?BN_CLICKED:CBN_SELCHANGE))return false;
        Channel c=track().channel;
        switch(id){
        case ID_CHAIN:fxIndex=size_t(selection(id));mixerLayout();layout();return true;
        case ID_DB:c.db=selection(id)-60;break;
        case ID_PAN:c.pan=selection(id)-100;break;
        case ID_MUTE:c.mute=IsDlgButtonChecked(window,id)!=0;break;
        case ID_SOLO:c.solo=IsDlgButtonChecked(window,id)!=0;break;
        case ID_FXADD:{
            auto choice=chooseEffect(window,track().name);
            if(choice<0 || choice>2)return true;
            c.fx.push_back(defaultSlot(Effect(choice)));fxIndex=c.fx.size()-1;
            break;
        }
        case ID_FXDEL:{
            auto prompt=std::wstring(L"Удалить ")+fxName(c.fx.at(fxIndex).type)+L" с дорожки «"+track().name+L"»?\nИсходная запись сохранится.";
            if(MessageBoxW(window,prompt.c_str(),L"Удалить эффект",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return true;
            c.fx.erase(c.fx.begin()+fxIndex);break;
        }
        case ID_FXUP:std::swap(c.fx.at(fxIndex),c.fx.at(fxIndex-1));--fxIndex;break;
        case ID_FXDOWN:std::swap(c.fx.at(fxIndex),c.fx.at(fxIndex+1));++fxIndex;break;
        case ID_BYPASS:c.fx.at(fxIndex).bypass=IsDlgButtonChecked(window,id)!=0;break;
        case ID_PARAM:{
            auto& f=c.fx.at(fxIndex);f.amount[f.bankB]=limits(f.type).first+selection(id);break;
        }
        default:return false;
        }
        applyChannel(project.selected,c);
        if(id==ID_FXADD || id==ID_FXDEL)SetFocus(GetDlgItem(window,c.fx.empty()?ID_FXADD:ID_PARAM));
        return true;
    }
    void midiLayout() {
        auto edited=editorTrack();bool ins=instrument(),open=edited!=nullptr;
        SetDlgItemTextW(window,ID_LEVELTITLE,ins?L"Исполнение":L"Уровень входа");
        SetDlgItemTextW(window,ID_LATLABEL,ins?L"Тембр":L"Сдвиг, мс");
        SetDlgItemTextW(window,ID_INPUTLABEL,ins?L"MIDI-вход":L"Аудиовход");
        SetDlgItemTextW(window,ID_IMPORT,ins?L"Импорт MIDI…":L"Импорт аудио…");
        mixerLayout();
        if(open){
            SetDlgItemTextW(window,ID_EDITOR,editorVisible() || !ins?L"Монтаж":L"Редактор");
            std::wstring title=(edited->kind==Instrument::Drums?L"Шаги Drums":L"Piano roll · "+edited->name)+
                std::wstring(L" · такт клипа ")+std::to_wstring(gridPage+1)+L" · 1/16";
            SetDlgItemTextW(window,ID_GRIDTITLE,title.c_str());
            InvalidateRect(GetDlgItem(window,ID_GRID),nullptr,FALSE);
        }
        layout();
    }
    void openEditor() {
        ui.lower=instrument()?Lower::Notes:Lower::Audio;keyRow=keyStep=0;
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
        ink::fill(dc,r,ink::panel);
        if(auto edited=editorTrack()){
            auto font=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0)));
            SetBkMode(dc,TRANSPARENT);
            int margin=ui.px(62);
            auto rows=rowCount(edited->kind);auto clip=editorClip(*edited);
            auto x=[&](unsigned local){return margin+int(int64_t(local-project.time.bar(gridPage))*(r.right-margin)/project.time.bar());};
            for(unsigned row=0;row<rows;++row){
                auto pitch=pitchAt(row,edited->kind);
                static const wchar_t* names[]={L"C",L"C♯",L"D",L"D♯",L"E",L"F",L"F♯",L"G",L"G♯",L"A",L"A♯",L"B"};
                static const wchar_t* drums[]={L"Open hat",L"Hi-hat",L"Tom",L"Clap",L"Snare",L"Kick"};
                std::wstring label=edited->kind==Instrument::Drums?drums[row]:names[pitch%12]+std::to_wstring(int(pitch/12)-1);
                RECT key={0,LONG(row*r.bottom/rows),margin,LONG((row+1)*r.bottom/rows)};
                SetTextColor(dc,ink::muted);
                DrawTextW(dc,label.c_str(),-1,&key,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                for(unsigned step=0;step<project.time.steps();++step){
                    RECT cell={margin+LONG(step*(r.right-margin)/project.time.steps()),key.top,margin+LONG((step+1)*(r.right-margin)/project.time.steps()),key.bottom};
                    if(edited->kind==Instrument::Drums){InflateRect(&cell,-2,-2);ink::fill(dc,cell,ink::control);}
                    else {ink::fill(dc,cell,row%2?ink::canvas:ink::control);FrameRect(dc,&cell,ink::brush(ink::panel));}
                }
                for(auto& n:clip->notes){
                    unsigned first=std::max(project.time.bar(gridPage),n.start),end=std::min(project.time.bar(gridPage+1),n.end());
                    if(n.pitch!=pitch || first>=end)continue;
                    RECT box={x(first)+1,key.top+1,std::max(x(first)+3,x(end)-1),key.bottom-1};
                    if(edited->kind==Instrument::Drums){box.right=std::max<LONG>(box.left+2,x(first+project.time.step(1))-2);InflateRect(&box,-1,-1);}
                    ink::fill(dc,box,edited->kind==Instrument::Drums?ink::drum:ink::keys);
                }
            }
            if(GetFocus()==h){
                RECT cell={margin+LONG(keyStep*(r.right-margin)/project.time.steps()),LONG(keyRow*r.bottom/rows),
                    margin+LONG((keyStep+1)*(r.right-margin)/project.time.steps()),LONG((keyRow+1)*r.bottom/rows)};
                FrameRect(dc,&cell,ink::brush(ink::mint));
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
        if(elapsedMs()*rate/1000<project.time.bar())return;
        receive((on?0x90:0x80)|(track().kind==Instrument::Drums?9:0)|(pitch<<8)|(velocity<<16),midiTime());
    }
    void gridMouse(HWND h,UINT msg,int x,int y,WPARAM flags) {
        if(!editorVisible() || (busy() && !midiRecording && !looping))return;
        RECT r;GetClientRect(h,&r);int margin=ui.px(62);auto rows=rowCount(track().kind);
        unsigned row=std::clamp<int>(y*int(rows)/std::max(1L,r.bottom),0,rows-1),pitch=pitchAt(row,track().kind);
        unsigned col=std::clamp<int>((x-margin)*int(project.time.steps())/std::max(1L,r.right-margin),0,project.time.steps()-1);
        unsigned step=gridPage*project.time.steps()+col,frame=stepFrame(step),end=stepFrame(step+1);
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
            if(msg==WM_GETDLGCODE)return DLGC_WANTARROWS|((w==VK_RETURN || w==VK_DELETE)?DLGC_WANTMESSAGE:0);
            if(msg==WM_KEYDOWN && app.editorVisible() && !app.busy()){
                unsigned rows=app.rowCount(app.track().kind);
                if(w==VK_LEFT && app.keyStep) --app.keyStep;
                else if(w==VK_RIGHT && app.keyStep+1<app.project.time.steps())++app.keyStep;
                else if(w==VK_UP && app.keyRow)--app.keyRow;
                else if(w==VK_DOWN && app.keyRow+1<rows)++app.keyRow;
                else if(w==VK_RETURN || w==VK_DELETE){
                    RECT r;GetClientRect(h,&r);int margin=app.ui.px(62);
                    int x=margin+(app.keyStep*2+1)*(r.right-margin)/(app.project.time.steps()*2),y=(app.keyRow*2+1)*r.bottom/(rows*2);
                    app.gridMouse(h,w==VK_DELETE?WM_RBUTTONDOWN:WM_LBUTTONDOWN,x,y,0);
                    app.gridMouse(h,WM_LBUTTONUP,x,y,0);
                }else return DefSubclassProc(h,msg,w,l);
                InvalidateRect(h,nullptr,FALSE);return 0;
            }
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
        audio.beginBeatAt(project.cursor,project.time);
        auto backing=project.mix(replacing?int(project.selected):-1,project.cursor);
        audio.play(std::move(backing),outputs.at(selection(ID_OUTPUT)),&layer,true);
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
            auto frame=afterPrime(ms)*rate/1000;
            if(frame>=project.time.bar() && frame-project.time.bar()<=end)receive(data,unsigned(frame-project.time.bar()));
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
        for (int id : {ID_INPUT, ID_OUTPUT, ID_NAME, ID_REFRESH, ID_TRACK, ID_SAVE, ID_SAVE_AS, ID_NEW, ID_LOAD, ID_LATENCY}) en(id, !busy);
        en(ID_ARM, !busy && (instrument()?(!midiArmed && selection(ID_PORT)>=0):(!audio.armed() && selection(ID_INPUT)>=0)) && GetWindowTextLengthW(GetDlgItem(window,ID_NAME)) > 0);
        en(ID_TEMPO,!busy && !project.hasAudioClips());
        en(ID_ADD,!busy && project.tracks.size()<8);
        for(int id:{ID_TYPE,ID_PORT,ID_SOUND,ID_REPLACE,ID_EDITOR,ID_PATTERN})en(id,!busy);
        for(int id:{ID_DOWN,ID_UP,ID_BARBACK,ID_BARFORWARD,ID_QUANT,ID_VELOCITY,ID_LEN})en(id,editorVisible() && (!busy || looping));
        en(ID_PATTERN,!busy && instrument() && !project.patternConflict() && project.cursor<=maxFrames-project.time.bar());
        en(ID_EXISTING,!busy && instrument() && project.patternConflict());
        en(ID_GRID,editorVisible());en(ID_CHOOSE_OUTPUT,!busy);
        en(ID_LOOP,editorVisible() && (!busy || looping) && selection(ID_OUTPUT)>=0);
        if(mixerVisible)mixerControls();
        en(ID_EXPORT,!busy && hasMusic());
        auto clip=project.selectedClip();
        en(ID_ALIGN,!busy && clip && clip->captureSkip);
        for(int id:{ID_CLIPS,ID_SNAP,ID_BAR,ID_CURSOR,ID_GO,ID_END,ID_CLEAR,ID_IMPORT,ID_ZIN,ID_ZOUT,ID_PREV,ID_NEXT}) en(id,!busy);
        for(int id:{ID_MOVE,ID_LEFT,ID_RIGHT,ID_SPLIT,ID_FADEIN,ID_FADEOUT,ID_FADEMS}) en(id,!busy && clip && (!instrument() || id==ID_MOVE || id==ID_LEFT || id==ID_RIGHT || id==ID_SPLIT));
        en(ID_UNDO,!busy && project.canUndo());en(ID_REDO,!busy && project.canUndo(true));
        en(ID_RECORD, !busy && (instrument()?midiArmed:audio.armed()) && selection(ID_OUTPUT)>=0);
        en(ID_STOP, busy);
        const bool playable=hasMusic() && project.cursor<project.duration();
        en(ID_PLAY,!busy && playable && selection(ID_OUTPUT)>=0);
        auto help=[&](bool play)->std::wstring{
            if(busy)return L"Нажмите «Стоп»";
            if(!ui.reason.empty())return ui.reason+L". Выберите выход";
            if(play)return playable?L"Пробел":hasMusic()?L"Верните курсор к началу":L"Добавьте клип";
            return (instrument()?midiArmed:audio.armed())?L"Начать после такта отсчёта":L"Подготовьте дорожку кнопкой R";
        };
        ui.transportHelp(ID_PLAY,L"Воспроизведение · "+help(true));
        ui.transportHelp(ID_RECORD,L"Запись · "+help(false));
        const wchar_t* state=project.dirty()?L"Есть несохранённые изменения":project.draft?L"Черновик":L"Проект сохранён";
        if(project.restored && project.dirty())state=L"Восстановлено · не сохранено";
        SetDlgItemTextW(window,ID_SAVE_STATE,state);
        SetDlgItemTextW(window,ID_PROJECTNAME,project.draft?L"Новый проект":project.manifest.stem().c_str());
        en(ID_OPEN, !busy && !last.empty());
        en(ID_START,!busy && hasMusic());en(ID_EDITTAB,!busy);en(ID_FXTAB,!busy || bool(liveMix));
        en(ID_MIXER,!busy || bool(liveMix));en(ID_PROJECT,!busy);
        for(size_t i=0;i<project.tracks.size();++i){
            for(int bank:{ID_STRIP,ID_FADER,ID_HEADER_MUTE,ID_HEADER_SOLO,ID_CARD_MUTE,ID_CARD_SOLO,ID_CARD_PAN})
                en(bank+int(i),!busy || bool(liveMix));
            en(ID_HEADER_ARM+int(i),!busy && !midiRecording);
            en(ID_TRACK_MENU+int(i),!busy && !midiRecording && !project.emptyStudio);
        }
        en(ID_INSPECT_MUTE,!busy || bool(liveMix));en(ID_INSPECT_SOLO,!busy || bool(liveMix));
    }
    void updateRoute(std::wstring& route,const std::wstring& value){
        if(route==value)return;
        auto previous=route;
        route=value;
        try{project.checkpoint();}
        catch(...){route=previous;showTrack();throw;}
    }
    void arm() {
        if(instrument()){
            if(selection(ID_PORT)<0)throw std::runtime_error("Choose a MIDI input");
            midiArmed=true;openEditor();say(L"MIDI-вход готов. Нажмите «Запись».");return;
        }
        const auto& ep = inputs.at(selection(ID_INPUT));
        audio.monitor(ep);
        updateRoute(track().input,ep.key());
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
        pollOutput();
        unsigned playhead=project.cursor;
        if(busy() && !looping){
            auto ms=elapsedMs();
            if(audio.recording() || midiRecording)ms=ms>project.time.countMs()?ms-project.time.countMs():0;
            playhead+=unsigned(std::min<ULONGLONG>(maxFrames-playhead,ms*rate/1000));
        }
        wchar_t pos[48]{};swprintf_s(pos,L"%03u : %02u : %03u",1+project.time.beatAt(playhead)/project.time.numerator,1+project.time.beatAt(playhead)%project.time.numerator,project.time.tick(playhead));
        SetDlgItemTextW(window,ID_CLOCK,pos);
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
        bool punchEnd=project.rangeEnd>project.cursor && elapsedMs()>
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
        if(audio.recording() || midiRecording){
            auto frames=elapsedMs()*rate/1000;
            if(frames<project.time.bar())meter+=L"   Отсчёт "+std::to_wstring(project.time.numerator-project.time.beatAt(unsigned(frames)));
            else if(audio.recording())meter+=L"   •   "+std::to_wstring((frames-project.time.bar())/rate)+L" с";
        }
        SetDlgItemTextW(window, ID_PEAK, instrument()?(midiRecording?L"● MIDI":L"MIDI"):meter.c_str());
    }
public:
    explicit StudioWindow(Path file):initial(std::move(file)) {}
    bool pcKey(const MSG& m) {
        if(m.message==WM_KEYDOWN && GetFocus()==GetDlgItem(window,ID_TEMPO)){
            if(m.wParam==VK_ESCAPE){SetDlgItemInt(window,ID_TEMPO,project.time.bpm,FALSE);return true;}
            if(m.wParam==VK_RETURN || ((GetKeyState(VK_CONTROL)&0x8000) && m.wParam=='S')){
                SetFocus(GetDlgItem(window,ID_PROJECT));if(m.wParam==VK_RETURN)return true;
            }
        }
        if(m.message==WM_KEYDOWN && (!midiRecording || m.wParam==VK_ESCAPE)){
            wchar_t cls[40]{};GetClassNameW(GetFocus(),cls,40);
            bool edit=!_wcsicmp(cls,L"Edit") || !_wcsicmp(cls,L"ComboBox");
            bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            int id=0;
            if(!busy() && !midiRecording && GetFocus()==GetDlgItem(window,ID_TIMELINE)){
                std::optional<ClipCommand> command;
                if(!ctrl && m.wParam==VK_DELETE)command=ClipCommand::Erase;
                if(ctrl)switch(m.wParam){
                    case 'D':command=ClipCommand::Duplicate;break;
                    case 'B':command=ClipCommand::Split;break;
                    case 'C':command=ClipCommand::Copy;break;
                    case 'X':command=ClipCommand::Cut;break;
                    case 'V':command=ClipCommand::Paste;break;
                }
                if(command){
                    if(!(m.lParam&(1L<<30)))try{clipAction(*command);}catch(const std::exception& e){say(wide(e.what()));}
                    return true;
                }
            }
            if(midiRecording && m.wParam==VK_ESCAPE)id=ID_STOP;
            else if(m.wParam==VK_F4 && !(GetKeyState(VK_MENU)&0x8000))id=ID_INSPECT;
            else if(ctrl && m.wParam=='O')id=ID_LOAD;
            else if(ctrl && m.wParam=='S')id=GetKeyState(VK_SHIFT)<0?ID_SAVE_AS:ID_SAVE;
            else if(!edit && (GetFocus()!=GetDlgItem(window,ID_GRID) || project.canUndoNotes(false)) && ctrl && m.wParam=='Z')id=ID_UNDO;
            else if(!edit && (GetFocus()!=GetDlgItem(window,ID_GRID) || project.canUndoNotes(true)) && ctrl && m.wParam=='Y')id=ID_REDO;
            else if(!edit && !ctrl && m.wParam=='R')id=ID_HEADER_ARM+int(project.selected);
            else if(!edit && !ctrl && m.wParam==VK_SPACE && _wcsicmp(cls,L"Button"))id=busy()?ID_STOP:ID_PLAY;
            if(id){if(!(m.lParam&(1L<<30)) && IsWindowEnabled(GetDlgItem(window,id)))SendMessage(window,WM_COMMAND,id,0);return true;}
        }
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
                try { project=startup(); }
                catch (const std::exception& ex) {
                    MessageBoxW(h,wide(ex.what()).c_str(),L"MaxStudio",MB_ICONERROR);
                    DestroyWindow(h); return TRUE;
                }
                SetWindowTextW(h,L"MaxStudio " STUDIO_VERSION L" · Локальная студия");
                SetDialogDpiChangeBehavior(h,DDC_DISABLE_ALL,DDC_DISABLE_ALL);
                auto timeline=GetDlgItem(h,ID_TIMELINE);
                SetWindowLongPtr(timeline,GWL_STYLE,GetWindowLongPtr(timeline,GWL_STYLE)|WS_CLIPSIBLINGS);
                ui.init(h);fresh=project.draft && !project.dirty() && !hasMusic() && project.tracks.size()==1;initialized=true;
                SetDlgItemTextW(h,ID_PORTHELP,L"Velocity / шаги");SendDlgItemMessage(h,ID_TEMPO,EM_SETLIMITTEXT,3,0);SetDlgItemTextW(h,ID_FOOTER,L"MaxStudio " STUDIO_VERSION);
                SetDlgItemTextW(h,ID_ARM,L"Подготовить");SetDlgItemTextW(h,ID_OPEN,L"Открыть WAV");
                SetDlgItemTextW(h,ID_ADD,L"+ Дорожка");SetDlgItemTextW(h,ID_EXPORT,L"Экспорт");
                MONITORINFO mi{sizeof(mi)};GetMonitorInfo(MonitorFromWindow(h,MONITOR_DEFAULTTOPRIMARY),&mi);
                auto work=mi.rcWork;int width=std::min<int>(ui.px(1440),work.right-work.left);
                int height=std::min<int>(ui.px(900),work.bottom-work.top);
                SetWindowPos(h,nullptr,work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,SWP_NOZORDER);

                combo(ID_TYPE,{L"Audio",L"Drums",L"Bass",L"Keys"},0);
                SetDlgItemInt(h,ID_VELOCITY,96,FALSE);SetDlgItemInt(h,ID_LEN,1,FALSE);
                SetWindowSubclass(GetDlgItem(h,ID_PREVIEW),previewProc,1,reinterpret_cast<DWORD_PTR>(this));
                SetDlgItemTextW(h,ID_TIMELINE,L"Таймлайн");SetDlgItemTextW(h,ID_GRID,L"Сетка нот");
                SetWindowSubclass(GetDlgItem(h,ID_GRID),gridProc,1,reinterpret_cast<DWORD_PTR>(this));
                SetWindowSubclass(GetDlgItem(h,ID_TIMELINE),timelineProc,1,reinterpret_cast<DWORD_PTR>(this));
                CheckDlgButton(h,ID_SNAP,BST_CHECKED);
                SetDlgItemInt(h,ID_BAR,1,FALSE);SetDlgItemInt(h,ID_FADEMS,50,FALSE);
                reveal(project.cursor);
                SetDlgItemInt(h,ID_LATENCY,40,FALSE);
                SendDlgItemMessageW(h,ID_NAME,EM_SETLIMITTEXT,64,0);
                showTrack();
                SetTimer(h, 1, 80, nullptr);
                refresh();syncTimeline();controls();
                if(project.restored || project.recoveryFailed)reportOpen();
                return TRUE;
            }
            if(auto color=ink::colors(msg,wp,lp))return color;
            if(msg==WM_ERASEBKGND && initialized){ui.paint(reinterpret_cast<HDC>(wp));return TRUE;}
            if(msg==WM_SIZE && initialized){layout();return TRUE;}
            if(msg==WM_DPICHANGED && initialized){
                ui.fonts(HIWORD(wp));auto r=*reinterpret_cast<RECT*>(lp);
                SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER);layout();return TRUE;
            }
            if(msg==WM_GETMINMAXINFO && initialized){
                auto mm=reinterpret_cast<MINMAXINFO*>(lp);mm->ptMinTrackSize={ui.px(822),ui.px(464)};return TRUE;
            }
            if(msg==WM_HSCROLL && lp){
                auto source=reinterpret_cast<HWND>(lp);
                int id=GetDlgCtrlID(source);
                bool pan=id>=ID_CARD_PAN && id<ID_CARD_PAN+8;
                int index=id-(pan?ID_CARD_PAN:ID_FADER);
                if(index>=0 && index<int(project.tracks.size()) && IsWindowEnabled(source) && LOWORD(wp)!=TB_THUMBTRACK){
                    auto channel=project.tracks[index].channel;
                    int value=int(SendMessage(source,TBM_GETPOS,0,0))-(pan?100:60);
                    int& parameter=pan?channel.pan:channel.db;
                    if(parameter!=value){parameter=value;applyChannel(index,channel);}
                    return TRUE;
                }
            }
            if(msg==WM_DRAWITEM){
                auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);auto id=item.CtlID;
                const Track* strip=id>=ID_STRIP && id<ID_STRIP+project.tracks.size()?&project.tracks[id-ID_STRIP]:nullptr;
                bool active=strip?strip==&track():id==ID_EDITTAB?!mixerVisible:id==ID_MIXER?ui.lower==Lower::Mixer:
                    id==ID_DETAILS?(ui.lower==Lower::Mixer?ui.mixDetails:ui.clipDetails):
                    id==ID_FXTAB?ui.lower==Lower::Effects:id==ID_INSPECT?ui.inspector&&!ui.devices:id==ID_AUDIOSET&&ui.inspector&&ui.devices;
                if(id>=ID_FXSLOT && id<ID_FXSLOT+8)active=id==ID_FXSLOT+fxIndex;
                if((id==ID_FX_A || id==ID_FX_B) && fxIndex<track().channel.fx.size())
                    active=track().channel.fx[fxIndex].bankB==(id==ID_FX_B);
                return ink::button(item,active,strip);
            }
            if(msg==WM_COMMAND && LOWORD(wp)==IDCANCEL){
                if(ui.inspector){ui.inspector=false;layout();SetFocus(GetDlgItem(h,ID_INSPECT));}
                return TRUE;
            }
            if(msg==MidiInput::packet && midiRecording){auto f=afterPrime(DWORD(lp))*rate/1000;if(f>=project.time.bar())receive(unsigned(wp),unsigned(f-project.time.bar()));return TRUE;}
            if(msg==WM_DESTROY){RemovePropW(h,studioWindow);PostQuitMessage(0);return TRUE;}
            if(midiRecording && msg==MidiInput::lost){finishMidi(true);return TRUE;}
            if(midiRecording && msg==WM_ACTIVATEAPP && !wp && track().port.empty()){
                for(auto& pitch:pcDown)if(pitch>=0){keyEvent(pitch,false);pitch=-1;}
                if(mousePitch>=0){keyEvent(mousePitch,false);mousePitch=-1;}
            }
            if(msg==WM_CONTEXTMENU){
                int id=GetDlgCtrlID(reinterpret_cast<HWND>(wp));
                if((id>=ID_TRACK_MENU && id<ID_TRACK_MENU+8) || (id>=ID_HEADER_MUTE && id<ID_HEADER_ARM+8)){
                    size_t lane=id>=ID_TRACK_MENU?id-ID_TRACK_MENU:(id-ID_HEADER_MUTE)%8;
                    trackMenu(lane,{short(LOWORD(lp)),short(HIWORD(lp))});return TRUE;
                }
            }
            if(msg==WM_DEVICECHANGE)checkedDevices=0;
            if (msg == WM_TIMER) { tick(); return TRUE; }
            if(msg==WM_CLOSE){switchProject(WM_CLOSE);return TRUE;}
            if(msg==WM_COPYDATA){
                const auto* data=reinterpret_cast<const COPYDATASTRUCT*>(lp);
                if(!data || data->dwData!=openRequest || !data->lpData || data->cbData<2 ||
                   data->cbData>65536 || data->cbData%sizeof(wchar_t))return FALSE;
                auto text=static_cast<const wchar_t*>(data->lpData);
                const auto n=data->cbData/sizeof(wchar_t);
                if(wcsnlen_s(text,n)!=n-1)return FALSE;
                if(IsIconic(h))ShowWindow(h,SW_RESTORE);
                SetForegroundWindow(GetLastActivePopup(h));
                if(*text && forwarded.empty() && IsWindowEnabled(h) && !switching){
                    if(busy() || midiRecording)say(L"Транспорт активен. Для открытия проекта нажмите «Стоп».");
                    else{
                        Path request=text;
                        if(request.is_absolute() && !_wcsicmp(request.extension().c_str(),L".maxstudio")){
                            forwarded=std::move(request);PostMessage(h,processRequest,0,0);
                        }
                    }
                }
                SetWindowLongPtr(h,DWLP_MSGRESULT,TRUE);return TRUE;
            }
            if(msg==processRequest){
                Path file;file.swap(forwarded);
                if(!file.empty())switchProject(ID_LOAD,file);
                return TRUE;
            }
            if (msg != WM_COMMAND) return FALSE;
            int id = LOWORD(wp), event = HIWORD(wp);
            if(id==ID_TEMPO && event==EN_KILLFOCUS && initialized){commitTempo();return TRUE;}
            if(event==BN_CLICKED && id>=ID_STRIP && id<ID_STRIP+int(project.tracks.size())){
                selectStrip(id-ID_STRIP);return TRUE;
            }
            if(event==BN_CLICKED && id>=ID_FXSLOT && id<ID_FXSLOT+int(track().channel.fx.size())){
                fxIndex=id-ID_FXSLOT;mixerLayout();layout();return TRUE;
            }
            if(event==BN_CLICKED && id>=ID_TRACK_MENU && id<ID_TRACK_MENU+8){
                trackMenu(id-ID_TRACK_MENU,{-1,-1});return TRUE;
            }
            if(trackCommand(id,event) || mixCommand(id,event))return TRUE;
            if (id == ID_NAME && event == EN_CHANGE) { if(updating)return TRUE; if (audio.armed()) audio.disarm();
                wchar_t text[65]{}; GetDlgItemTextW(h,ID_NAME,text,65);
                if (!project.tracks.empty() && track().name!=text){
                    auto previous=track().name;
                    track().name=text;
                    try{project.checkpoint();}catch(...){
                        track().name=previous;updating=true;SetDlgItemTextW(h,ID_NAME,previous.c_str());updating=false;throw;
                    }
                }
                listTracks(); controls(); return TRUE; }
            if(id==ID_TRACK && event==CBN_SELCHANGE) {
                project.selected=static_cast<size_t>(selection(ID_TRACK));
                project.secondary.clear();project.clipId=track().clips.empty()?L"":track().clips.back().id;showTrack(); controls(); return TRUE;
            }
            if(id==ID_CLIPS && event==CBN_SELCHANGE) {
                project.secondary.clear();project.clipId=track().clips.at(selection(ID_CLIPS)).id;syncTimeline();controls();return TRUE;
            }
            if(id==ID_CURSOR && event==EN_KILLFOCUS && !updating && !busy()) {
                BOOL ok;auto pos=GetDlgItemInt(h,ID_CURSOR,&ok,FALSE);
                if(ok && pos<=maxFrames){if(pos!=project.cursor)setCursor(snapped(pos));}else syncTimeline();
                return TRUE;
            }
            if(id==ID_SOUND && event==CBN_SELCHANGE){project.setSound(selection(ID_SOUND));syncTimeline();controls();return TRUE;}
            if(id==ID_PORT && event==CBN_SELCHANGE){auto index=selection(ID_PORT);updateRoute(track().port,index?ports.at(index-1).key:L"");midiArmed=false;controls();return TRUE;}
            if (id == ID_INPUT && event == CBN_SELCHANGE) {
                audio.disarm(); updateRoute(track().input,inputs.at(selection(ID_INPUT)).key()); say(L"Вход выбран. Нажмите «Подготовить» для проверки уровня.");
            } else if (id == ID_OUTPUT && event == CBN_SELCHANGE) {
                useOutput(selection(ID_OUTPUT));
            } else if (event == BN_CLICKED && IsWindowEnabled(GetDlgItem(h,id))) {
                switch (id) {
                case ID_PROJECT:projectMenu();break;
                case ID_START:setCursor(0);break;
                case ID_AUDIOSET:case ID_INSPECT:{
                    bool devices=id==ID_AUDIOSET;
                    ui.inspector=!ui.inspector || ui.devices!=devices;ui.devices=devices;layout();break;
                }
                case ID_DETAILS:{
                    bool& details=ui.lower==Lower::Mixer?ui.mixDetails:ui.clipDetails;
                    details=!details;layout();
                    if(details)SetFocus(GetDlgItem(h,ui.lower==Lower::Mixer?ID_DB:ID_BAR));
                    break;
                }
                case ID_EDITTAB:panel(Lower::Audio);break;
                case ID_FXTAB:panel(Lower::Effects);break;
                case ID_ADD:{
                    auto setup=chooseTrack(h,Instrument(selection(ID_TYPE)),(fresh || project.emptyStudio)?L"Ритм":L"Аудиодорожка",preference(L"Input"));
                    if(!setup)break;
                    Track created;created.kind=setup->kind;created.name=setup->name;
                    created.input=setup->input;created.port=setup->port;created.sound=setup->sound;
                    project.addTrack(std::move(created),fresh && !hasMusic());
                    fresh=false;ui.inspector=false;ui.devices=false;ui.lower=Lower::Audio;mixerVisible=false;
                    refresh();showTrack();arm();syncTimeline();break;
                }
                case ID_NEW:case ID_LOAD:switchProject(id);break;
                case ID_SAVE:case ID_SAVE_AS:saveCurrent(id==ID_SAVE_AS);break;
                case ID_EXPORT: {
                    auto path=exportDialog(h,project,exportSettings);
                    say(path.empty()?L"Экспорт отменён.":L"Экспорт завершён · "+path.wstring());break;
                }
                case ID_GO: case ID_END: {
                    BOOL ok;unsigned bar=GetDlgItemInt(h,ID_BAR,&ok,FALSE);
                    if(!ok || !bar || bar>maxFrames/project.time.bar()) throw std::runtime_error("Invalid bar");
                    if(id==ID_GO) setCursor(project.time.bar(bar-1));
                    else {
                        if(project.time.bar(bar)<=project.cursor) throw std::runtime_error("End must follow cursor");
                        project.rangeEnd=project.time.bar(bar);syncTimeline();
                    }
                    break;
                }
                case ID_CLEAR:project.rangeEnd=0;syncTimeline();break;
                case ID_ZIN:case ID_ZOUT:
                    manualZoom=true;pageBars=id==ID_ZIN?std::max(1u,pageBars/2):std::min(64u,pageBars*2);
                    reveal(project.cursor);syncTimeline();break;
                case ID_NEXT:case ID_PREV:
                    pageStart=unsigned(std::clamp<int64_t>(int64_t(pageStart)+(id==ID_NEXT?1:-1)*int64_t(pageBars*project.time.bar()),0,maxFrames-pageBars*project.time.bar()));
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
                case ID_UNDO:case ID_REDO:{
                    bool notes=editorVisible();
                    auto previous=track().id;
                    project.undo(id==ID_REDO);
                    if(previous!=track().id){
                        editorId.clear();fxIndex=0;gridPage=0;
                        if(!mixerVisible)ui.lower=Lower::Audio;
                    }
                    if(project.emptyStudio){ui.inspector=false;ui.devices=false;}
                    if(notes && instrument() && project.selectedClip())editorId=project.clipId;
                    pageStart=0;reveal(project.cursor);showTrack();say(id==ID_UNDO?L"Действие отменено.":L"Действие повторено.");break;
                }
                case ID_IMPORT: {
                    auto path=choose(false,true,instrument());if(path.empty()) break;
                    if(instrument())project.importMidi(path);else project.importWave(path);
                    showTrack();say(instrument()?L"MIDI добавлен на курсоре.":L"WAV добавлен на курсоре.");break;
                }
                case ID_CHOOSE_OUTPUT:{
                    std::vector<Endpoint> in,out;enumerate(in,out);
                    auto missing=missingName.empty()?ui.reason:missingName+L" · отключено";
                    int i=chooseOutput(window,out,missing);
                    if(i>=0){outputs=std::move(out);fill(ID_OUTPUT,outputs,chosenOutput);useOutput(i);}
                    break;
                }
                case ID_REFRESH: refresh();setupMidiTrack();midiLayout();break;
                case ID_EDITOR: if(editorVisible() || !instrument()){editorId.clear();midiLayout();}else openEditor();break;
                case ID_DOWN:basePitch=basePitch>=12?basePitch-12:0;midiLayout();break;
                case ID_UP:basePitch=std::min(116u,basePitch+12);midiLayout();break;
                case ID_BARBACK:if(gridPage)--gridPage;midiLayout();break;
                case ID_BARFORWARD:if(project.time.bar(gridPage+1)<maxFrames-project.selectedClip()->start)++gridPage;midiLayout();break;
                case ID_QUANT: {
                    auto notes=project.selectedClip()->notes;
                    for(auto& n:notes)n.start=stepFrame(unsigned((uint64_t(n.start)*project.time.bpm*4+MusicalTime::pulse/2)/MusicalTime::pulse));
                    updateNotes(std::move(notes));break;
                }
                case ID_EXISTING:{
                    if(auto overlap=project.patternConflict()){
                        auto key=overlap->id;
                        project.selectClip(project.selected,key);
                        openEditor();syncTimeline();say(L"Выбран существующий клип.");
                    }
                    break;
                }
                case ID_PATTERN: {
                    if(project.patternConflict()){
                        say(L"Этот диапазон занят. Выберите существующий клип или свободный такт.");break;
                    }
                    project.newPattern();openEditor();syncTimeline();say(L"Пустой клип · такт "+std::to_wstring(1+project.time.beatAt(project.cursor)/project.time.numerator));break;
                }
                case ID_CLICK:
                    audio.enableClick(IsDlgButtonChecked(h,ID_CLICK)==BST_CHECKED);
                    InvalidateRect(GetDlgItem(h,ID_CLICK),nullptr,FALSE);break;
                case ID_LOOP:
                    if(looping)stop(false);
                    else {
                        layer.prepare(track().kind,track().sound);
                        audio.beginBeatAt(0,project.time);
                        layer.pattern(project.renderPattern(*project.selectedClip(),track().kind,track().sound));
                        audio.play({},outputs.at(selection(ID_OUTPUT)),&layer);looping=true;started=GetTickCount64();SetDlgItemTextW(h,ID_LOOP,L"Стоп");
                    }break;
                case ID_ARM:
                    if(fresh || project.emptyStudio){PostMessage(h,WM_COMMAND,ID_ADD,0);break;}
                    arm();fresh=false;syncTimeline();break;
                case ID_ALIGN: {
                    BOOL valid=FALSE;
                    auto ms=GetDlgItemInt(h,ID_LATENCY,&valid,FALSE);
                    if(!valid || ms>500) throw std::runtime_error("Latency must be 0..500 ms");
                    auto offset=project.selectedClip()->captureLead+ms*rate/1000;
                    project.edit(Edit::Align,offset);syncTimeline();
                    say(L"Сдвиг сохранён для дорожки «"+track().name+L"». Прослушайте микс.");
                    break;
                }
                case ID_RECORD: {
                    if(instrument()){startMidi();break;}
                    BOOL valid=FALSE; auto latency=GetDlgItemInt(h,ID_LATENCY,&valid,FALSE);
                    if (!valid || latency>500) throw std::runtime_error("Latency must be 0..500 ms");
                    auto backing=project.mix(static_cast<int>(project.selected),project.cursor);
                    pendingId=uuid(); skip=project.time.bar()+latency*rate/1000;
                    project.checkpoint(); project.stageTake(project.selected,pendingId,skip);
                    audio.beginBeatAt(project.cursor,project.time);
                    audio.overdub(project.manifest.parent_path()/(pendingId+L".wav"),inputs.at(selection(ID_INPUT)),
                                  outputs.at(selection(ID_OUTPUT)),std::move(backing));
                    started = GetTickCount64(); say(L"Вступайте на первую долю после такта отсчёта. «Стоп» сохранит дубль."); break;
                }
                case ID_STOP: stop(true); break;
                case ID_PLAY: {
                    const auto& output = outputs.at(selection(ID_OUTPUT));
                    if(project.cursor>=project.duration())throw std::runtime_error("No audio after cursor");
                    auto mixer=std::make_unique<Mixer>(project,project.cursor,project.duration());
                    audio.beginBeatAt(project.cursor,project.time);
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
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_PROGRESS_CLASS|ICC_BAR_CLASSES}; InitCommonControlsEx(&cc);
    try {
        int argc=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
        Path initial;
        if (args && argc==2) initial=std::filesystem::absolute(args[1]);
        if (args) LocalFree(args);
        SingleInstance session;
        if(!session.first(initial))return 0;
        StudioWindow app(initial);
        HWND window=CreateDialogParamW(instance,MAKEINTRESOURCEW(DIALOG_MAIN),nullptr,dialog,reinterpret_cast<LPARAM>(&app));
        if(!window || !IsWindow(window))return 1;
        SetPropW(window,studioWindow,HANDLE(1));
        for(int size:{ICON_BIG,ICON_SMALL}){
            int edge=GetSystemMetricsForDpi(size==ICON_BIG?SM_CXICON:SM_CXSMICON,GetDpiForWindow(window));
            auto icon=LoadImageW(instance,MAKEINTRESOURCEW(ID_STUDIO_ICON),IMAGE_ICON,edge,edge,LR_SHARED);
            SendMessageW(window,WM_SETICON,size,LPARAM(icon));
        }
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

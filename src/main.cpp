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
    size_t selected=0;
    std::wstring pendingId;
    unsigned skip=0;
    Track& track() { return project.tracks.at(selected); }
    bool hasMusic() const {
        return std::any_of(project.tracks.begin(),project.tracks.end(),[](const Track& t){return !t.source.empty();});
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
            auto label=t.name+(t.source.empty()?L"":L"  • WAV");
            SendDlgItemMessageW(window,ID_TRACK,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendDlgItemMessageW(window,ID_TRACK,CB_SETCURSEL,selected,0);
    }
    void showTrack() {
        audio.disarm();
        listTracks();
        auto name=track().name;
        SetDlgItemTextW(window,ID_NAME,name.c_str());
        if (!track().source.empty() && track().skip>=Session::leadFrames)
            SetDlgItemInt(window,ID_LATENCY,((track().skip-Session::leadFrames)*1000+rate/2)/rate,FALSE);
        fill(ID_INPUT,inputs,track().input.empty()?preference(L"Input"):track().input);
        last=track().source.empty()?Path{}:project.manifest.parent_path()/(track().source+L".wav");
        SetDlgItemTextW(window,ID_PATH,(last.empty()?project.manifest:last).c_str());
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
    void controls() {
        bool busy = audio.recording() || audio.playing();
        auto en = [&](int id, bool enabled) { EnableWindow(GetDlgItem(window,id), enabled); };
        for (int id : {ID_INPUT, ID_OUTPUT, ID_NAME, ID_REFRESH, ID_TRACK, ID_SAVE, ID_NEW, ID_LOAD, ID_LATENCY}) en(id, !busy);
        en(ID_ARM, !busy && !audio.armed() && selection(ID_INPUT) >= 0 && GetWindowTextLengthW(GetDlgItem(window,ID_NAME)) > 0);
        en(ID_ADD,!busy && project.tracks.size()==1);
        en(ID_EXPORT,!busy && hasMusic());
        en(ID_ALIGN,!busy && !last.empty());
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
            last = project.finishTake(audio,selected,pendingId,skip);
            SetDlgItemTextW(window, ID_PATH, last.c_str());

            listTracks();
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
        if (audio.recording() && audio.needsStop()) { stop(true); controls(); }
        if (audio.playing() && audio.playbackEnded()) {
            if (!tail) tail = GetTickCount64();
            if (GetTickCount64() - tail > 200) { stop(false); controls(); }
        } else if (audio.playing() && audio.outputLost()) {
            audio.stopPlaying(); say(L"Выход отключён. Обновите устройства и выберите другой выход."); controls();
        }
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
                selected=static_cast<size_t>(selection(ID_TRACK)); showTrack(); controls(); return TRUE;
            }
            if (id == ID_INPUT && event == CBN_SELCHANGE) {
                audio.disarm(); track().input=inputs.at(selection(ID_INPUT)).key(); say(L"Вход выбран. Нажмите «Подготовить» для проверки уровня.");
            } else if (id == ID_OUTPUT && event == CBN_SELCHANGE) {
                remember(L"Output", outputs.at(selection(ID_OUTPUT)).key());
            } else if (event == BN_CLICKED && IsWindowEnabled(GetDlgItem(h,id))) {
                switch (id) {
                case ID_ADD:
                    project.add(); selected=1; showTrack(); project.save();
                    say(L"Выберите вход соло и нажмите «Подготовить»."); break;
                case ID_NEW: {
                    project.save(); auto next=Project::create(projects);
                    project=std::move(next); selected=0; showTrack(); say(L"Новый проект."); break;
                }
                case ID_SAVE: {
                    auto path=choose(true,false); if(path.empty()) break;
                    project.saveAs(path); showTrack(); say(L"Проект сохранён: "+path.wstring()); break;
                }
                case ID_LOAD: {
                    auto path=choose(false,false); if(path.empty()) break;
                    project.save();
                    if (!std::filesystem::equivalent(path,project.manifest)) project=Project::open(path);
                    selected=0; showTrack(); say(L"Проект открыт: "+project.manifest.wstring()); break;
                }
                case ID_EXPORT: {
                    auto path=choose(true,true); if(path.empty()) break;
                    project.exportMix(path); say(L"Стереомикс сохранён: "+path.wstring()); break;
                }
                case ID_REFRESH: refresh(); break;
                case ID_ARM: arm(); break;
                case ID_ALIGN: {
                    BOOL valid=FALSE;
                    auto ms=GetDlgItemInt(h,ID_LATENCY,&valid,FALSE);
                    if(!valid || ms>500) throw std::runtime_error("Latency must be 0..500 ms");
                    auto offset=Session::leadFrames+ms*rate/1000;
                    if(std::filesystem::file_size(last)<=44+uint64_t(offset)*4)
                        throw std::runtime_error("Offset exceeds take length");
                    auto previous=track().skip;
                    track().skip=offset;
                    try { project.save(); } catch(...) { track().skip=previous; throw; }
                    say(L"Сдвиг сохранён для дорожки «"+track().name+L"». Прослушайте микс.");
                    break;
                }
                case ID_RECORD: {
                    BOOL valid=FALSE; auto latency=GetDlgItemInt(h,ID_LATENCY,&valid,FALSE);
                    if (!valid || latency>500) throw std::runtime_error("Latency must be 0..500 ms");
                    auto backing=project.mix(static_cast<int>(selected));
                    pendingId=uuid(); skip=Session::leadFrames+latency*rate/1000;
                    project.save(); project.stageTake(selected,pendingId,skip);
                    audio.overdub(project.manifest.parent_path()/(pendingId+L".wav"),inputs.at(selection(ID_INPUT)),
                                  outputs.at(selection(ID_OUTPUT)),std::move(backing));
                    started = GetTickCount64(); say(L"Три щелчка отсчёта, затем играйте. «Стоп» сохранит дубль."); break;
                }
                case ID_STOP: stop(true); break;
                case ID_PLAY: {
                    const auto& output = outputs.at(selection(ID_OUTPUT));
                    audio.play(project.mix(), output); tail = 0;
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
            say(L"Ошибка: " + wide(e.what()) + L". Проверьте устройство, доступ к микрофону и место на диске.");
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

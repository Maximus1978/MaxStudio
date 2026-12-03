#include <algorithm>
#include "audio.hpp"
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
std::wstring takeName(std::wstring track) {
    GUID id{};
    if (FAILED(CoCreateGuid(&id))) throw std::runtime_error("Cannot allocate take ID");
    wchar_t guid[40]{};
    StringFromGUID2(id, guid, 40);
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t date[32];
    swprintf_s(date, L"%04u-%02u-%02u_%02u-%02u-%02u", t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    for (auto& c : track) if (c < 32 || wcschr(L"<>:\"/\\|?*", c)) c = L'_';
    return std::wstring(date) + L"_" + track + L"_" + std::wstring(guid+1,36) + L".wav";
}
class StudioWindow {
    HWND window{};
    Session audio;
    Path root = dataFolder(), folder = root / L"Recordings", last;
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
        fill(ID_INPUT, inputs, inputKey); fill(ID_OUTPUT, outputs, outputKey);
        if (inputs.empty()) say(L"Входы не найдены. Подключите микрофон или Spark по USB и обновите устройства.");
        else if (selection(ID_INPUT) < 0) say(L"Прежний вход недоступен. Выберите доступный вход и нажмите «Подготовить».");
        else say(L"Выберите вход и нажмите «Подготовить», чтобы увидеть уровень.");
    }
    void controls() {
        bool busy = audio.recording() || audio.playing();
        auto en = [&](int id, bool enabled) { EnableWindow(GetDlgItem(window,id), enabled); };
        for (int id : {ID_INPUT, ID_OUTPUT, ID_NAME, ID_REFRESH}) en(id, !busy);
        en(ID_ARM, !busy && !audio.armed() && selection(ID_INPUT) >= 0 && GetWindowTextLengthW(GetDlgItem(window,ID_NAME)) > 0);
        en(ID_RECORD, !busy && audio.armed());
        en(ID_STOP, busy);
        en(ID_PLAY, !busy && !last.empty() && selection(ID_OUTPUT) >= 0);
        en(ID_OPEN, !busy && !last.empty());
    }
    void arm() {
        const auto& ep = inputs.at(selection(ID_INPUT));
        audio.monitor(ep);
        remember(L"Input", ep.key());
        say(L"Вход готов · " + ep.name + L" · " + audio.format(false));
    }
    void stop(bool resume, bool disconnected = false) {
        if (audio.recording()) {
            bool capped = audio.needsStop();
            last = audio.stopRecording();
            SetDlgItemTextW(window, ID_PATH, last.c_str());
            remember(L"LastTake", last.filename().wstring());
            if (resume && !disconnected) arm();
            say(disconnected ? L"Вход отключён. Полученная часть сохранена. Обновите устройства." :
                capped ? L"Достигнуто ограничение 120 секунд. WAV сохранён." : L"WAV сохранён. Нажмите «Прослушать» или «Открыть WAV».");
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
        if (audio.recording()) meter += L"   •   " + std::to_wstring((GetTickCount64()-started)/1000) + L" с";
        SetDlgItemTextW(window, ID_PEAK, meter.c_str());
    }
public:
    INT_PTR handle(HWND h, UINT msg, WPARAM wp) {
        window = h;
        try {
            if (msg == WM_INITDIALOG) {
                std::filesystem::create_directories(folder);
                SetDlgItemTextW(h, ID_NAME, L"Аудиодорожка 1");
                Path name = preference(L"LastTake");
                if (!name.empty() && name == name.filename() && name.extension() == L".wav" && std::filesystem::is_regular_file(folder/name)) {
                    last = folder/name;
                    SetDlgItemTextW(h, ID_PATH, last.c_str());
                }
                SetTimer(h, 1, 80, nullptr);
                refresh(); controls(); return TRUE;
            }
            if (msg == WM_TIMER) { tick(); return TRUE; }
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
                if (audio.recording() || audio.playing()) stop(false);
                KillTimer(h,1); EndDialog(h,0); return TRUE;
            }
            if (msg != WM_COMMAND) return FALSE;
            int id = LOWORD(wp), event = HIWORD(wp);
            if (id == ID_NAME && event == EN_CHANGE) { if (audio.armed()) audio.disarm(); controls(); return TRUE; }
            if (id == ID_INPUT && event == CBN_SELCHANGE) {
                audio.disarm(); say(L"Вход выбран. Нажмите «Подготовить» для проверки уровня.");
            } else if (id == ID_OUTPUT && event == CBN_SELCHANGE) {
                remember(L"Output", outputs.at(selection(ID_OUTPUT)).key());
            } else if (event == BN_CLICKED && IsWindowEnabled(GetDlgItem(h,id))) {
                switch (id) {
                case ID_REFRESH: refresh(); break;
                case ID_ARM: arm(); break;
                case ID_RECORD: {
                    wchar_t name[49]{}; GetDlgItemTextW(h, ID_NAME, name, 49);
                    audio.record(folder/takeName(name));
                    started = GetTickCount64(); say(L"Идёт запись. Нажмите «Стоп», чтобы сохранить WAV."); break;
                }
                case ID_STOP: stop(true); break;
                case ID_PLAY: {
                    const auto& output = outputs.at(selection(ID_OUTPUT));
                    audio.play(last, output); tail = 0;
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
        StudioWindow app;
        return DialogBoxParamW(instance, MAKEINTRESOURCEW(DIALOG_MAIN), nullptr, dialog, reinterpret_cast<LPARAM>(&app)) == -1 ? 1 : 0;
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, studio::wide(e.what()).c_str(), L"MaxStudio", MB_ICONERROR);
        return 1;
    }
}

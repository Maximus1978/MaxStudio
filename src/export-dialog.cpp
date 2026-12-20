#include "export-dialog.hpp"
#include "studio-ui.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdexcept>
#include <future>
#include <cmath>

namespace studio {
namespace {
struct Options {
    ExportSettings settings;
    bool range;
    const Project& project;
    std::future<float> peak;
    std::atomic<bool> cancel{false};
    bool requested=true;
    ~Options(){cancel=true;if(peak.valid())peak.wait();}
};
void updatePeak(HWND h,Options& opt){
    if(opt.peak.valid()){
        if(opt.peak.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{
            float value=opt.peak.get();
            if(!opt.cancel){
                wchar_t text[96]{};
                if(value>0)swprintf_s(text,L"Master · %.1f дБFS · %s",20*std::log10(value/32768.f),
                                       value>32767?L"перегрузка":L"без перегрузки");
                else wcscpy_s(text,L"Master · тишина");
                SetDlgItemTextW(h,ID_RENDER_PEAK,text);
            }
        }catch(const std::exception&){SetDlgItemTextW(h,ID_RENDER_PEAK,L"Пик недоступен · проверьте исходники");}
    }
    if(!opt.requested)return;
    opt.requested=false;opt.cancel=false;
    if(opt.settings.stems){SetDlgItemTextW(h,ID_RENDER_PEAK,L"Дорожки · общий старт и длительность");return;}
    bool range=SendDlgItemMessage(h,ID_INTERVAL,CB_GETCURSEL,0,0)==1;
    unsigned first=range?opt.project.cursor:0,end=range?opt.project.rangeEnd:opt.project.duration();
    SetDlgItemTextW(h,ID_RENDER_PEAK,L"Расчёт пика микса…");
    try{
        opt.peak=std::async(std::launch::async,[&opt,first,end](){
            Mixer mixer(opt.project,first,end);
            std::array<float,4096> pcm;float peak=0;
            while(!opt.cancel){
                unsigned n=mixer.block(pcm.data(),unsigned(pcm.size()/2));
                if(!n)break;
                for(unsigned i=0;i<n*2;++i)peak=std::max(peak,std::abs(pcm[i]));
            }
            return peak;
        });
    }catch(const std::exception&){SetDlgItemTextW(h,ID_RENDER_PEAK,L"Не удалось запустить расчёт пика");}
}
INT_PTR CALLBACK options(HWND h,UINT msg,WPARAM w,LPARAM l) {
    auto* opt=reinterpret_cast<Options*>(GetWindowLongPtrW(h,DWLP_USER));
    if(msg==WM_INITDIALOG){
        ink::style(h);opt=reinterpret_cast<Options*>(l);SetWindowLongPtrW(h,DWLP_USER,l);
        auto fill=[&](int id,const wchar_t* a,const wchar_t* b,bool second){
            SendDlgItemMessage(h,id,CB_ADDSTRING,0,LPARAM(a));SendDlgItemMessage(h,id,CB_ADDSTRING,0,LPARAM(b));
            SendDlgItemMessage(h,id,CB_SETCURSEL,second,0);
        };

        CheckRadioButton(h,ID_MIXMODE,ID_STEMMODE,opt->settings.stems?ID_STEMMODE:ID_MIXMODE);
        fill(ID_INTERVAL,L"Весь проект",L"Выбранный диапазон",opt->range && opt->settings.selection);
        EnableWindow(GetDlgItem(h,ID_INTERVAL),opt->range);
        fill(ID_HZ,L"44100",L"48000",opt->settings.hz==48000);
        fill(ID_BITS,L"16",L"24",opt->settings.bits==24);SetTimer(h,1,120,nullptr);return TRUE;
    }
    if(msg==WM_TIMER && opt){updatePeak(h,*opt);return TRUE;}
    if(msg==WM_COMMAND && LOWORD(w)==ID_INTERVAL && HIWORD(w)==CBN_SELCHANGE){
        opt->cancel=true;opt->requested=true;SetDlgItemTextW(h,ID_RENDER_PEAK,L"Расчёт пика микса…");return TRUE;
    }
    if(auto color=ink::colors(msg,w,l))return color;
    if(msg==WM_DRAWITEM){
        auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(l);
        return ink::button(item,opt && item.CtlID==(opt->settings.stems?ID_STEMMODE:ID_MIXMODE));
    }
    if(msg==WM_COMMAND && (LOWORD(w)==ID_MIXMODE || LOWORD(w)==ID_STEMMODE)){
        opt->settings.stems=LOWORD(w)==ID_STEMMODE;opt->cancel=true;opt->requested=true;
        for(auto id:{ID_MIXMODE,ID_STEMMODE})InvalidateRect(GetDlgItem(h,id),nullptr,TRUE);
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(w)==IDOK){
        auto second=[&](int id){return SendDlgItemMessage(h,id,CB_GETCURSEL,0,0)==1;};
        opt->settings={second(ID_HZ)?48000u:rate,second(ID_BITS)?24u:16u,opt->settings.stems,second(ID_INTERVAL)};
        EndDialog(h,IDOK);return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    return FALSE;
}
struct Job {
    const Project& project;Path path;ExportSettings cfg;
    std::atomic<bool> cancel{false},done{false};
    std::atomic<unsigned> percent{0};
    std::thread worker;
    std::exception_ptr error;
    bool published=false;
};
INT_PTR CALLBACK progress(HWND h,UINT msg,WPARAM w,LPARAM l) {
    auto* job=reinterpret_cast<Job*>(GetWindowLongPtrW(h,DWLP_USER));
    if(msg==WM_INITDIALOG) {
        job=reinterpret_cast<Job*>(l);SetWindowLongPtrW(h,DWLP_USER,l);
        try {
            job->worker=std::thread([job]{
                try {
                    exportAudio(job->project,job->path,job->cfg,[&](unsigned at,unsigned total){
                        job->percent=unsigned(uint64_t(at)*100/total);return !job->cancel;
                    });
                    job->published=true;
                }catch(...){job->error=std::current_exception();}
                job->done=true;
            });
        }catch(...){job->error=std::current_exception();EndDialog(h,IDCANCEL);return TRUE;}
        SetTimer(h,1,60,nullptr);return TRUE;
    }
    if(msg==WM_TIMER && job){
        SendDlgItemMessage(h,ID_PERCENT,PBM_SETPOS,job->percent,0);
        if(job->done){KillTimer(h,1);EndDialog(h,IDOK);}return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){
        job->cancel=true;EnableWindow(GetDlgItem(h,IDCANCEL),FALSE);return TRUE;
    }
    return FALSE;
}
}
Path exportDialog(HWND h,const Project& p,ExportSettings& cfg) {
    auto module=GetModuleHandle(nullptr);Options opt{cfg,p.rangeEnd>p.cursor,p};
    if(DialogBoxParam(module,MAKEINTRESOURCE(DIALOG_EXPORT),h,options,LPARAM(&opt))!=IDOK)return {};
    cfg=opt.settings;Path dest;
    if(cfg.stems){
        BROWSEINFOW pick{};pick.hwndOwner=h;pick.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
        pick.lpszTitle=L"Выберите папку для нового комплекта stems";
        auto initial=p.manifest.parent_path().wstring();
        pick.lParam=LPARAM(initial.c_str());
        pick.lpfn=[](HWND dialog,UINT message,LPARAM,LPARAM path)->int {
            if(message==BFFM_INITIALIZED)SendMessageW(dialog,BFFM_SETSELECTIONW,TRUE,path);
            return 0;
        };
        auto pid=SHBrowseForFolderW(&pick);if(!pid)return {};
        wchar_t path[MAX_PATH]{};bool ok=SHGetPathFromIDListW(pid,path);CoTaskMemFree(pid);
        if(!ok)throw std::runtime_error("Choose a local directory");
        auto name=p.manifest.stem().wstring()+L"-stems";
        dest=Path(path)/name;
        for(unsigned i=2;std::filesystem::exists(dest);++i)dest=Path(path)/(name+L"-"+std::to_wstring(i));
    }else{
        wchar_t buffer[32768]{};OPENFILENAMEW picker{sizeof(picker)};
        picker.hwndOwner=h;picker.lpstrFile=buffer;picker.nMaxFile=32768;
        picker.lpstrFilter=L"Stereo PCM WAV\0*.wav\0";picker.lpstrDefExt=L"wav";
        picker.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
        if(!GetSaveFileNameW(&picker))return {};
        dest=buffer;
    }
    Job job{p,dest,cfg};
    auto result=DialogBoxParam(module,MAKEINTRESOURCE(DIALOG_PROGRESS),h,progress,LPARAM(&job));
    if(job.worker.joinable())job.worker.join();
    if(result==-1)throw std::runtime_error("Cannot open export progress");
    if(job.error && !job.cancel)std::rethrow_exception(job.error);
    return job.published?dest:Path{};
}
}

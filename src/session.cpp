#include "session.hpp"
#include <stdexcept>

namespace studio {
bool SingleInstance::first(const Path& path){
    for(unsigned i=0;i<400;++i){
        DWORD wait=WaitForSingleObject(mutex,0);
        if(wait==WAIT_OBJECT_0 || wait==WAIT_ABANDONED)return true;
        if(wait!=WAIT_TIMEOUT)break;
        HWND target=nullptr;
        EnumWindows([](HWND h,LPARAM result)->BOOL{
            if(!GetPropW(h,studioWindow))return TRUE;
            *reinterpret_cast<HWND*>(result)=h;return FALSE;
        },LPARAM(&target));
        if(!target){Sleep(25);continue;}
        DWORD pid=0;GetWindowThreadProcessId(target,&pid);
        AllowSetForegroundWindow(pid);
        COPYDATASTRUCT request{openRequest,DWORD((path.native().size()+1)*sizeof(wchar_t)),
                               const_cast<wchar_t*>(path.c_str())};
        DWORD_PTR result=0;
        if(SendMessageTimeoutW(target,WM_COPYDATA,0,LPARAM(&request),SMTO_ABORTIFHUNG|SMTO_BLOCK,4000,&result) && result)
            return false;
        if(IsWindow(target))break;
    }
    throw std::runtime_error("MaxStudio is not responding. Try again.");
}

namespace {
struct Form {
    std::wstring label;
    const std::vector<Endpoint>* devices=nullptr;
};
INT_PTR CALLBACK prompt(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG){
        const auto& f=*reinterpret_cast<Form*>(l);
        ink::style(h);
        SendDlgItemMessageW(h,ID_D_TITLE,WM_SETFONT,SendDlgItemMessageW(GetWindow(h,GW_OWNER),ID_CTITLE,WM_GETFONT,0,0),TRUE);
        if(!f.devices)SetDlgItemTextW(h,ID_UNSAVED_TEXT,(L"В проекте «"+f.label+L"» есть несохранённые изменения.").c_str());
        else{
            int selected=0,n=0;
            for(auto& device:*f.devices){
                auto text=device.preferred?L"Системный выход · "+device.name:device.name;
                SendDlgItemMessageW(h,ID_AVAILABLE,CB_ADDSTRING,0,LPARAM(text.c_str()));
                if(device.preferred)selected=n;
                ++n;
            }
            SendDlgItemMessageW(h,ID_AVAILABLE,CB_SETCURSEL,selected,0);
            SetDlgItemTextW(h,ID_MISSING,f.label.c_str());
            EnableWindow(GetDlgItem(h,IDOK),n>0);
        }
        return TRUE;
    }
    if(msg==WM_DRAWITEM)return ink::button(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
    if(auto brush=ink::colors(msg,w,l))return brush;
    if(msg==WM_CLOSE){EndDialog(h,IDCANCEL);return TRUE;}
    if(msg==WM_COMMAND){
        int id=LOWORD(w);
        if(id==IDOK && GetDlgItem(h,ID_AVAILABLE)){
            int i=int(SendDlgItemMessageW(h,ID_AVAILABLE,CB_GETCURSEL,0,0));
            if(i>=0)EndDialog(h,100+i);
            return TRUE;
        }
        if(id==IDCANCEL || id==IDOK || id==ID_DISCARD){EndDialog(h,id);return TRUE;}
    }
    return FALSE;
}
}
int askSave(HWND owner,const std::wstring& name){
    Form form{name};
    return int(DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(DIALOG_UNSAVED),owner,prompt,LPARAM(&form)));
}
int chooseOutput(HWND owner,const std::vector<Endpoint>& outputs,const std::wstring& missing){
    Form form{missing,&outputs};
    return int(DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(DIALOG_OUTPUT),owner,prompt,LPARAM(&form)))-100;
}
}

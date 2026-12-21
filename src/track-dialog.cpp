#include "track-dialog.hpp"
#include "studio-ui.hpp"
#include <cmath>

namespace studio {
namespace {
INT_PTR CALLBACK renameDialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(h,DWLP_USER,l);
        ink::style(h);
        SendDlgItemMessage(h,ID_RENAME_TEXT,EM_SETLIMITTEXT,64,0);
        SetDlgItemTextW(h,ID_RENAME_TEXT,reinterpret_cast<std::wstring*>(l)->c_str());
        SendDlgItemMessage(h,ID_RENAME_TEXT,EM_SETSEL,0,-1);
        return TRUE;
    }
    if(msg==WM_DRAWITEM)return ink::button(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    if(msg==WM_COMMAND && (LOWORD(w)==IDOK || (LOWORD(w)==ID_RENAME_TEXT && HIWORD(w)==EN_CHANGE))){
        wchar_t value[65]{};
        GetDlgItemTextW(h,ID_RENAME_TEXT,value,65);
        bool valid=std::wstring(value).find_first_not_of(L" \t")!=std::wstring::npos;
        EnableWindow(GetDlgItem(h,IDOK),valid);
        if(LOWORD(w)==IDOK && valid){
            *reinterpret_cast<std::wstring*>(GetWindowLongPtrW(h,DWLP_USER))=value;
            EndDialog(h,IDOK);
        }
        return TRUE;
    }
    return ink::colors(msg,w,l);
}
struct Draft {
    TrackSetup setup;
    Session preview;
    std::vector<Endpoint> inputs;
    std::vector<MidiPort> ports;
    std::wstring lastInput, audioName;
    int audioChoice=-1, midiChoice=0;
    bool suggested=true, filling=false;
};
int index(HWND h,int id){return int(SendDlgItemMessage(h,id,CB_GETCURSEL,0,0));}
void append(HWND h,int id,const std::wstring& value){
    SendDlgItemMessageW(h,id,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(value.c_str()));
}
void enableCreate(HWND h,const Draft& d){
    BOOL ready=d.setup.kind==Instrument::Audio?d.preview.armed():index(h,ID_NEW_INPUT)>=0;
    EnableWindow(GetDlgItem(h,IDOK),ready && GetWindowTextLengthW(GetDlgItem(h,ID_NEW_NAME))>0);
}
void listen(HWND h,Draft& d){
    d.preview.disarm();
    if(d.setup.kind==Instrument::Audio){
        d.audioChoice=index(h,ID_NEW_INPUT);
        if(d.audioChoice>=0)d.preview.monitor(d.inputs.at(d.audioChoice));
    }else d.midiChoice=index(h,ID_NEW_INPUT);
    enableCreate(h,d);
}
void showKind(HWND h,Draft& d){
    d.filling=true;
    d.setup.kind=Instrument(index(h,ID_NEW_KIND));
    bool audio=d.setup.kind==Instrument::Audio;
    auto name=audio?d.audioName:d.setup.kind==Instrument::Drums?L"Drums":d.setup.kind==Instrument::Bass?L"Bass":L"Keys";
    if(d.suggested)SetDlgItemTextW(h,ID_NEW_NAME,name.c_str());
    SetDlgItemTextW(h,ID_NEW_INPUT_LABEL,audio?L"Аудиовход":L"MIDI-вход");
    SendDlgItemMessage(h,ID_NEW_INPUT,CB_RESETCONTENT,0,0);
    if(audio){for(auto& ep:d.inputs)append(h,ID_NEW_INPUT,ep.name);}
    else{append(h,ID_NEW_INPUT,L"Клавиатура ПК / мышь");for(auto& port:d.ports)append(h,ID_NEW_INPUT,port.name);}
    SendDlgItemMessage(h,ID_NEW_INPUT,CB_SETCURSEL,audio?d.audioChoice:d.midiChoice,0);
    for(int id:{ID_NEW_SOUND_LABEL,ID_NEW_SOUND})ShowWindow(GetDlgItem(h,id),audio?SW_HIDE:SW_SHOW);
    for(int id:{ID_METER,ID_PEAK})ShowWindow(GetDlgItem(h,id),audio?SW_SHOW:SW_HIDE);
    if(!audio){
        SendDlgItemMessage(h,ID_NEW_SOUND,CB_RESETCONTENT,0,0);
        auto sounds=d.setup.kind==Instrument::Drums?std::pair{L"Studio kit",L"Electronic kit"}:
                    d.setup.kind==Instrument::Bass?std::pair{L"Round bass",L"Picked bass"}:std::pair{L"Electric keys",L"Bell keys"};
        append(h,ID_NEW_SOUND,sounds.first);append(h,ID_NEW_SOUND,sounds.second);
        SendDlgItemMessage(h,ID_NEW_SOUND,CB_SETCURSEL,0,0);
    }
    d.filling=false;
    SetDlgItemTextW(h,ID_STATUS,audio && d.audioChoice<0?L"Выберите доступный аудиовход.":L"После создания нажмите Record для начала записи.");
    listen(h,d);
}
INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto d=reinterpret_cast<Draft*>(GetWindowLongPtr(h,DWLP_USER));
    try{
        if(msg==WM_INITDIALOG){
            d=reinterpret_cast<Draft*>(l);SetWindowLongPtr(h,DWLP_USER,l);ink::style(h);
            SendDlgItemMessage(h,ID_NEW_NAME,EM_SETLIMITTEXT,64,0);
            for(auto kind:{L"Audio",L"Drums",L"Bass",L"Keys"})append(h,ID_NEW_KIND,kind);
            SendDlgItemMessage(h,ID_NEW_KIND,CB_SETCURSEL,int(d->setup.kind),0);
            SetTimer(h,1,100,nullptr);showKind(h,*d);return TRUE;
        }
        if(auto color=ink::colors(msg,w,l))return color;
        if(msg==WM_DRAWITEM)return ink::button(*reinterpret_cast<DRAWITEMSTRUCT*>(l),false);
        if(msg==WM_TIMER && d->preview.armed()){
            if(d->preview.captureLost()){d->preview.disarm();enableCreate(h,*d);SetDlgItemTextW(h,ID_STATUS,L"Вход отключён. Выберите другой источник.");return TRUE;}
            int peak=d->preview.readPeak();
            auto db=peak?int(std::round(20*std::log10(peak/32768.0))):-90;
            auto meter=L"Уровень входа · "+std::to_wstring(db)+L" dBFS";
            SetDlgItemTextW(h,ID_PEAK,meter.c_str());
            SendDlgItemMessage(h,ID_METER,PBM_SETPOS,std::clamp(db+80,0,80)*100/80,0);return TRUE;
        }
        if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
        if(msg!=WM_COMMAND || !d || d->filling)return FALSE;
        switch(LOWORD(w)){
        case ID_NEW_KIND:if(HIWORD(w)==CBN_SELCHANGE)showKind(h,*d);break;
        case ID_NEW_INPUT:if(HIWORD(w)==CBN_SELCHANGE)listen(h,*d);break;
        case ID_NEW_NAME:if(HIWORD(w)==EN_CHANGE){d->suggested=false;enableCreate(h,*d);}break;
        case IDOK:{
            if(!IsWindowEnabled(GetDlgItem(h,IDOK)))return TRUE;
            wchar_t name[65]{};GetDlgItemTextW(h,ID_NEW_NAME,name,65);d->setup.name=name;
            if(d->setup.kind==Instrument::Audio)d->setup.input=d->inputs.at(d->audioChoice).key();
            else{
                if(d->midiChoice>0)d->setup.port=d->ports.at(d->midiChoice-1).key;
                d->setup.sound=unsigned(index(h,ID_NEW_SOUND));
            }
            EndDialog(h,IDOK);break;
        }
        default:return FALSE;
        }
        return TRUE;
    }catch(const std::exception& error){
        EnableWindow(GetDlgItem(h,IDOK),FALSE);SetDlgItemTextW(h,ID_STATUS,wide(error.what()).c_str());return TRUE;
    }
}
}
std::optional<std::wstring> renameTrack(HWND owner,const std::wstring& name){
    auto result=name;
    if(DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCE(DIALOG_TRACK_RENAME),owner,renameDialog,LPARAM(&result))!=IDOK)
        return std::nullopt;
    return result;
}
std::optional<TrackSetup> chooseTrack(HWND owner,Instrument kind,const std::wstring& suggestedName,const std::wstring& lastInput){
    Draft d;d.setup.kind=kind;d.audioName=suggestedName;d.ports=midiPorts();
    std::vector<Endpoint> outputs;d.preview.devices(d.inputs,outputs);
    for(size_t i=0;i<d.inputs.size();++i)
        if(lastInput.empty()?d.inputs[i].preferred:d.inputs[i].key()==lastInput)d.audioChoice=int(i);
    if(DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCE(DIALOG_ADD_TRACK),owner,dialog,LPARAM(&d))==IDOK)return d.setup;
    return std::nullopt;
}
}

#include "save-dialog.hpp"
#include "studio-ui.hpp"
#include <shobjidl.h>
#include <wrl/client.h>

namespace studio {
namespace {
using Microsoft::WRL::ComPtr;
struct SaveForm { Project& project; Path parent; const Path& localParent; bool first; };
std::wstring nameText(HWND h){
    auto edit=GetDlgItem(h,ID_BUNDLE_NAME);
    std::wstring name(GetWindowTextLengthW(edit)+1,L'\0');
    name.resize(GetWindowTextW(edit,name.data(),static_cast<int>(name.size())));
    return name;
}
void preview(HWND h,const SaveForm& form){
    auto name=nameText(h);
    auto message=projectNameError(name);
    Path path;
    if(message.empty()){
        path=form.parent/name/(name+L".maxstudio");
        std::error_code ec;
        if(std::filesystem::exists(path.parent_path(),ec))message=L"Имя занято. Измените имя или выберите другую папку.";
        else if(ec || !std::filesystem::is_directory(form.parent,ec))message=L"Выберите доступную родительскую папку.";
    }
    ShowWindow(GetDlgItem(h,ID_BUNDLE_LOCAL),form.parent==form.localParent?SW_HIDE:SW_SHOW);
    SetDlgItemTextW(h,ID_BUNDLE_PARENT,form.parent.c_str());
    SetDlgItemTextW(h,ID_BUNDLE_PATH,path.c_str());
    SetDlgItemTextW(h,ID_BUNDLE_ERROR,message.c_str());
    EnableWindow(GetDlgItem(h,IDOK),message.empty());
}
void chooseParent(HWND h,SaveForm& form){
    ComPtr<IFileOpenDialog> picker;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))))
        throw std::runtime_error("Cannot open folder picker");
    FILEOPENDIALOGOPTIONS opts{};
    picker->GetOptions(&opts);
    picker->SetOptions(opts|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR);
    picker->SetTitle(L"Родительская папка проекта");
    ComPtr<IShellItem> item;
    if(SUCCEEDED(SHCreateItemFromParsingName(form.parent.c_str(),nullptr,IID_PPV_ARGS(&item))))picker->SetFolder(item.Get());
    if(picker->Show(h)!=S_OK)return;
    item.Reset();
    PWSTR path=nullptr;
    if(SUCCEEDED(picker->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){
        form.parent=path;CoTaskMemFree(path);preview(h,form);
    }
}
INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG)SetWindowLongPtrW(h,DWLP_USER,l);
    auto form=reinterpret_cast<SaveForm*>(GetWindowLongPtrW(h,DWLP_USER));
    if(!form)return FALSE;
    try{
        if(msg==WM_INITDIALOG){
            if(!form->first)SetWindowTextW(h,L"Сохранить как…");
            ink::style(h);
            SendDlgItemMessageW(h,ID_BUNDLE_NAME,EM_SETLIMITTEXT,32767,0);
            if(!form->first)SetDlgItemTextW(h,ID_BUNDLE_NAME,form->project.manifest.stem().c_str());
            preview(h,*form);return TRUE;
        }
        if(msg==WM_DRAWITEM)return ink::button(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
        if(auto brush=ink::colors(msg,w,l))return brush;
        if(msg==WM_COMMAND){
            switch(LOWORD(w)){
            case ID_BUNDLE_NAME:if(HIWORD(w)==EN_CHANGE)preview(h,*form);return TRUE;
            case ID_BUNDLE_LOCAL:
                form->parent=form->localParent;
                preview(h,*form);
                SetFocus(GetDlgItem(h,ID_BUNDLE_NAME));
                return TRUE;
            case ID_BUNDLE_BROWSE:chooseParent(h,*form);return TRUE;
            case IDCANCEL:EndDialog(h,IDCANCEL);return TRUE;
            case IDOK:
                preview(h,*form);
                if(IsWindowEnabled(GetDlgItem(h,IDOK))){
                    form->project.saveNamed(form->parent,nameText(h));
                    EndDialog(h,IDOK);
                }
                return TRUE;
            }
        }
    }catch(const std::filesystem::filesystem_error& error){
        const auto code=error.code();
        const auto& path=error.path1();
        bool staging=path.parent_path()==form->parent && path.filename().wstring().rfind(L".maxstudio-",0)==0;
        const wchar_t* message=L"Не удалось записать файлы проекта. Проверьте место и доступ к файлам.";
        if(code==std::errc::permission_denied || code.value()==ERROR_WRITE_PROTECT ||
           (staging && code==std::errc::no_such_file_or_directory))
            message=form->parent==form->localParent
                ?L"Windows запретила запись. Нажмите «Выбрать…» и укажите другую папку."
                :L"Windows запретила запись. Нажмите «Локальная папка» или выберите другое место.";
        else if(code==std::errc::no_space_on_device || code.value()==ERROR_HANDLE_DISK_FULL)
            message=L"Недостаточно места. Освободите место или нажмите «Выбрать…» для смены папки.";
        else if(code.value()==ERROR_SHARING_VIOLATION)
            message=L"Файл занят. Закройте программу, которая его использует, и повторите сохранение.";
        SetDlgItemTextW(h,ID_BUNDLE_ERROR,message);
        return TRUE;
    }catch(const std::exception&){
        SetDlgItemTextW(h,ID_BUNDLE_ERROR,L"Не удалось сохранить весь проект. Проверьте место, имя и доступ к папке.");
        return TRUE;
    }
    return FALSE;
}
}
bool saveProjectDialog(HWND owner,Project& project,const Path& lastParent,const Path& localParent,bool first){
    std::error_code ec;
    bool useLast=lastParent.is_absolute() && std::filesystem::is_directory(lastParent,ec);
    SaveForm form{project,useLast?lastParent:localParent,localParent,first};
    return DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(DIALOG_SAVE_PROJECT),owner,dialog,LPARAM(&form))==IDOK;
}
}

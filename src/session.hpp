#pragma once
#include "studio-ui.hpp"

namespace studio {
constexpr wchar_t studioWindow[] = L"MaxStudio.Session.07C";
constexpr ULONG_PTR openRequest=0x4D530701;
constexpr UINT processRequest=WM_APP+120;
// Local kernel objects are scoped to the interactive Windows session.
class SingleInstance {
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\MaxStudio.Main");
public:
    ~SingleInstance(){if(mutex)CloseHandle(mutex);}
    bool first(const Path& path);
};
int askSave(HWND owner,const std::wstring& name);
int chooseOutput(HWND owner,const std::vector<Endpoint>& outputs,const std::wstring& missing);
}

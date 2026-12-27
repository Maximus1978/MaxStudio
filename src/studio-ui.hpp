#pragma once
#include "project.hpp"
#include "controls.h"
#include <commctrl.h>
#include <set>
namespace studio {
namespace ink {
constexpr COLORREF canvas=RGB(20,23,28), panel=RGB(29,33,40), control=RGB(39,45,53),
 line=RGB(56,65,77), text=RGB(237,241,245), muted=RGB(169,182,198),
 mint=RGB(88,212,192), red=RGB(246,108,121), drum=RGB(219,143,122), keys=RGB(165,143,227);
void fill(HDC,const RECT&,COLORREF);
HBRUSH brush(COLORREF);
void label(HDC,const RECT&,const std::wstring&,COLORREF,UINT flags=DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
bool button(const DRAWITEMSTRUCT&,bool active=false,const Track* strip=nullptr);
INT_PTR colors(UINT,WPARAM,LPARAM);
void style(HWND);
}
int chooseEffect(HWND,const std::wstring&);
enum class Lower {Audio,Notes,Mixer,Effects};
class StudioUI {
    HFONT normal=nullptr,heading=nullptr;
    HWND window=nullptr,tip=nullptr;
    std::vector<RECT> mixerCards;
    size_t selectedCard=0;
    int toolbarEnd=0,panelTop=0,sideX=0,logicalWidth=0;
public:
    unsigned dpi=96;
    bool inspector=false,devices=false,clipDetails=false,mixDetails=false;
    Lower lower=Lower::Audio;
    ~StudioUI();
    void init(HWND);
    void fonts(unsigned);
    void arrange(const Project&,bool notesOpen,bool armed,bool fresh,size_t fxIndex);
    void paint(HDC) const;
    void hint(int id,const wchar_t* text);
    void transportHelp(int id,const std::wstring& value);
    std::wstring playHelp,recordHelp,reason;
    int px(int v) const {return MulDiv(v,dpi,96);}
};
}

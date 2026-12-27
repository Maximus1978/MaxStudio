#include "studio-ui.hpp"
#include <uxtheme.h>
#include <map>
#include <initguid.h>
#include <oleacc.h>
#include <cwchar>
namespace studio::ink {
HBRUSH brush(COLORREF c){
    static std::map<COLORREF,HBRUSH> brushes;
    auto& h=brushes[c];if(!h)h=CreateSolidBrush(c);return h;
}
void fill(HDC dc,const RECT& r,COLORREF c){FillRect(dc,&r,brush(c));}
void label(HDC dc,const RECT& area,const std::wstring& s,COLORREF color,UINT flags){
    RECT r=area;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    DrawTextW(dc,s.c_str(),-1,&r,flags|DT_NOPREFIX);
}
bool button(const DRAWITEMSTRUCT& item,bool active,const Track* strip){
    if(item.CtlType!=ODT_BUTTON)return false;
    auto id=item.CtlID;auto dc=item.hDC;auto r=item.rcItem;
    bool disabled=item.itemState&ODS_DISABLED;
    if(id>=ID_HEADER_MUTE && id<ID_CARD_PAN || id==ID_INSPECT_MUTE || id==ID_INSPECT_SOLO || id==ID_CLICK || id==ID_BYPASS)
        active=SendMessage(item.hwndItem,BM_GETCHECK,0,0)==BST_CHECKED;
    bool primary=active || id==ID_CHOOSE_OUTPUT || id==ID_PLAY || id==ID_EXPORT || id==IDOK;
    COLORREF bg=disabled?RGB(34,39,46):primary?mint:control;
    if(!disabled && !active && id>=ID_CARD_MUTE && id<ID_CARD_PAN)bg=canvas;
    if(!disabled && (item.itemState&ODS_SELECTED))bg=RGB(79,125,122);
    HPEN pen=CreatePen(PS_SOLID,1,strip?control:bg);
    auto oldPen=SelectObject(dc,pen),oldBrush=SelectObject(dc,brush(strip?control:bg));
    RoundRect(dc,r.left,r.top,r.right,r.bottom,6,6);
    SelectObject(dc,oldPen);DeleteObject(pen);SelectObject(dc,oldBrush);
    wchar_t name[200]{};GetWindowTextW(item.hwndItem,name,200);
    const wchar_t* glyph=id==ID_PLAY?L"▶":id==ID_STOP?L"■":id==ID_RECORD?L"●":id==ID_UNDO?L"↶":id==ID_REDO?L"↷":nullptr;
    if(id>=ID_HEADER_MUTE && id<ID_CARD_PAN){
        const wchar_t* symbols[]={L"M",L"S",L"R",L"M",L"S"};
        glyph=symbols[(id-ID_HEADER_MUTE)/8];
    }
    COLORREF fg=disabled?RGB(118,128,141):id==ID_RECORD?red:primary?canvas:text;
    if(glyph && (id==ID_PLAY || id==ID_STOP || id==ID_RECORD)){
        int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2,n=std::max(5,int(r.bottom-r.top)/5);
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));auto brushOld=SelectObject(dc,brush(fg));
        if(id==ID_RECORD)Ellipse(dc,cx-n,cy-n,cx+n+1,cy+n+1);
        else if(id==ID_STOP)Rectangle(dc,cx-n,cy-n,cx+n,cy+n);
        else {POINT pts[]={{cx-n/2,cy-n},{cx+n,cy},{cx-n/2,cy+n}};Polygon(dc,pts,3);}
        SelectObject(dc,brushOld);SelectObject(dc,pen);glyph=L"";
    }
    if(id>=ID_TRACK_MENU && id<ID_TRACK_MENU+8)glyph=L"⋯";
    if(id==ID_INSPECT){
        const int half=MulDiv(8,GetDpiForWindow(item.hwndItem),96);
        const int x=(r.right+r.left)/2,y=(r.top+r.bottom)/2;
        RECT outline{x-half,y-half+1,x+half+1,y+half};
        FrameRect(dc,&outline,brush(fg));
        fill(dc,{x+half/3,y-half+2,x+half/3+1,y+half-1},fg);
        glyph=L"";
    }
    auto oldFont=SelectObject(dc,reinterpret_cast<HFONT>(SendMessage(item.hwndItem,WM_GETFONT,0,0)));
    if(auto detail=wcschr(name,L'\n')){
        int inset=MulDiv(12,GetDpiForWindow(item.hwndItem),96);
        *detail++=0;
        label(dc,{inset,2,r.right-inset,r.bottom/2},name,fg);
        label(dc,{inset,r.bottom/2,r.right-inset,r.bottom-2},detail,primary||disabled?fg:muted);
    }else if(strip){
        int pad=MulDiv(10,GetDpiForWindow(item.hwndItem),96);
        label(dc,{pad,0,r.right-pad,r.bottom},name,active?mint:text);
    }else {
        std::wstring visible=glyph?glyph:name;
        visible.erase(std::remove(visible.begin(),visible.end(),L'&'),visible.end());
        label(dc,r,visible,fg,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    if(item.itemState&ODS_FOCUS){InflateRect(&r,-3,-3);FrameRect(dc,&r,brush(primary && !strip?canvas:text));}
    SelectObject(dc,oldFont);return true;
}
INT_PTR colors(UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_CTLCOLORDLG)return INT_PTR(brush(panel));
    if(msg!=WM_CTLCOLORSTATIC && msg!=WM_CTLCOLOREDIT && msg!=WM_CTLCOLORLISTBOX && msg!=WM_CTLCOLORBTN)return 0;
    auto dc=reinterpret_cast<HDC>(w);auto h=reinterpret_cast<HWND>(l);
    bool field=msg==WM_CTLCOLOREDIT || msg==WM_CTLCOLORLISTBOX;
    auto id=GetDlgCtrlID(h);COLORREF bg=field?canvas:panel;
    if((id>=ID_GAIN_VALUE && id<ID_PAN_VALUE+8) || (id>=ID_FADER && id<ID_FADER+8) ||
       (id>=ID_CARD_PAN && id<ID_CARD_PAN+8))bg=control;
    if(id==ID_CLOCK || id==ID_TEMPO || id==ID_SOURCE || id==ID_METER_TEXT || id==ID_TEMPO_NOTE || id==ID_COUNTIN)bg=canvas;
    if(id==ID_OUTPUT_REASON)bg=RGB(54,47,37);
    SetBkColor(dc,bg);SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,IsWindowEnabled(h)?(id==ID_SOURCE || id==ID_MASTER || id==ID_BOUNDS || id==ID_FXHELP || id==ID_TEMPO_NOTE?mint:text):muted);
    if(id==ID_OUTPUT_REASON || id==ID_SAVE_STATE || id==ID_SOURCE){
        wchar_t value[80]{};GetWindowTextW(h,value,80);
        if(id==ID_OUTPUT_REASON || wcsstr(value,L"несохранённые") || wcsstr(value,L"недоступен"))
            SetTextColor(dc,RGB(255,210,115));
        else if(id==ID_SAVE_STATE)SetTextColor(dc,muted);
    }
    return INT_PTR(brush(bg));
}
// Keep the Windows trackbar for input, accessibility and hit testing.
static LRESULT CALLBACK paintSlider(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(msg==WM_PAINT || msg==WM_PRINTCLIENT){
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        RECT r{},thumb{};GetClientRect(h,&r);SendMessage(h,TBM_GETTHUMBRECT,0,LPARAM(&thumb));
        int x=(thumb.left+thumb.right)/2,y=r.bottom/2;
        int radius=MulDiv(7,GetDpiForWindow(h),96);
        int edge=(thumb.right-thumb.left)/2+2;
        int half=std::max(1,radius/3);
        bool pan=GetDlgCtrlID(h)>=ID_CARD_PAN;
        int origin=pan?r.right/2:edge;
        fill(dc,r,control);
        fill(dc,{edge,y-half,r.right-edge,y+half},line);
        fill(dc,{std::min(origin,x),y-half,std::max(origin,x),y+half},IsWindowEnabled(h)?mint:muted);
        if(pan)fill(dc,{origin-1,y-radius/2,origin+1,y+radius/2},muted);
        auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
        auto oldBrush=SelectObject(dc,brush(IsWindowEnabled(h)?text:muted));
        Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
        SelectObject(dc,oldPen);SelectObject(dc,oldBrush);
        if(GetFocus()==h)FrameRect(dc,&r,brush(mint));
        if(msg==WM_PAINT)EndPaint(h,&ps);
        return 0;
    }
    auto result=DefSubclassProc(h,msg,w,l);
    if(msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==WM_ENABLE || msg==TBM_SETPOS ||
       msg==WM_KEYDOWN || msg==WM_LBUTTONDOWN || (msg==WM_MOUSEMOVE && (w&MK_LBUTTON)))
        InvalidateRect(h,nullptr,FALSE);
    return result;
}
static LRESULT CALLBACK paintButton(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(msg==WM_PAINT || msg==WM_PRINTCLIENT){
        PAINTSTRUCT paint{};auto dc=msg==WM_PAINT?BeginPaint(h,&paint):reinterpret_cast<HDC>(w);
        DRAWITEMSTRUCT item{};item.CtlType=ODT_BUTTON;item.CtlID=GetDlgCtrlID(h);item.hwndItem=h;item.hDC=dc;
        item.itemAction=ODA_DRAWENTIRE;GetClientRect(h,&item.rcItem);
        if(GetFocus()==h)item.itemState|=ODS_FOCUS;
        if(!IsWindowEnabled(h))item.itemState|=ODS_DISABLED;
        if(SendMessage(h,BM_GETSTATE,0,0)&BST_PUSHED)item.itemState|=ODS_SELECTED;
        SendMessage(GetParent(h),WM_DRAWITEM,item.CtlID,LPARAM(&item));
        if(msg==WM_PAINT)EndPaint(h,&paint);return 0;
    }
    auto result=DefSubclassProc(h,msg,w,l);
    if(msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==BM_SETSTATE || msg==WM_ENABLE)
        InvalidateRect(h,nullptr,FALSE);
    return result;
}
void style(HWND h){
    for(HWND c=GetWindow(h,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
        wchar_t cls[32]{};GetClassNameW(c,cls,32);auto style=GetWindowLongPtr(c,GWL_STYLE);
        if(!_wcsicmp(cls,L"Button") && ((style&BS_TYPEMASK)==BS_PUSHBUTTON || (style&BS_TYPEMASK)==BS_DEFPUSHBUTTON || (style&BS_PUSHLIKE)))
            SetWindowSubclass(c,paintButton,1,0);
        else if(!_wcsicmp(cls,L"ComboBox") || !_wcsicmp(cls,L"Edit") || !_wcsicmp(cls,L"Button"))
            SetWindowTheme(c,L"DarkMode_Explorer",nullptr);
    }
}
}
namespace studio {
static INT_PTR CALLBACK picker(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG){
        ink::style(h);
        SetDlgItemTextW(h,ID_PICK_TITLE,reinterpret_cast<const wchar_t*>(l));
        SendDlgItemMessage(h,ID_PICK_TITLE,WM_SETFONT,SendDlgItemMessage(GetWindow(h,GW_OWNER),ID_CTITLE,WM_GETFONT,0,0),TRUE);
        return TRUE;
    }
    if(msg==WM_DRAWITEM)return ink::button(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
    if(msg==WM_COMMAND){
        int id=LOWORD(w);
        if(id==IDCANCEL || (id>=ID_PICK_EQ && id<=ID_PICK_DELAY)){
            EndDialog(h,id);return TRUE;
        }
    }
    return ink::colors(msg,w,l);
}
int chooseEffect(HWND owner,const std::wstring& track){
    auto title=L"Эффекты  /  "+track;
    return int(DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCE(DIALOG_EFFECT),owner,picker,LPARAM(title.c_str())))-ID_PICK_EQ;
}
StudioUI::~StudioUI(){if(normal)DeleteObject(normal);if(heading)DeleteObject(heading);}
void StudioUI::fonts(unsigned value){
    dpi=value;
    auto create=[&](int height,int weight){return CreateFontW(-px(height),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
    HFONT next=create(14,FW_NORMAL),bold=create(18,FW_SEMIBOLD);
    SendMessage(window,WM_SETFONT,WPARAM(next),FALSE);
    for(HWND c=GetWindow(window,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
        int id=GetDlgCtrlID(c);bool heavy=id==ID_BRAND || id==ID_CLOCK || id==ID_HEADLINE || id==ID_CTITLE;
        SendMessage(c,WM_SETFONT,WPARAM(heavy?bold:next),FALSE);
    }
    if(normal)DeleteObject(normal);if(heading)DeleteObject(heading);normal=next;heading=bold;
}
static LRESULT CALLBACK focusHint(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
    HWND tip=reinterpret_cast<HWND>(data);
    if(msg==WM_SETFOCUS || msg==WM_KILLFOCUS){
        TOOLINFOW t{TTTOOLINFOW_V2_SIZE};t.hwnd=GetParent(h);t.uId=GetDlgCtrlID(h);t.uFlags=TTF_TRACK|TTF_ABSOLUTE;
        RECT r;GetWindowRect(h,&r);SendMessage(tip,TTM_TRACKPOSITION,0,MAKELPARAM(r.left,r.bottom+3));
        SendMessage(tip,TTM_TRACKACTIVATE,msg==WM_SETFOCUS,LPARAM(&t));
    }
    return DefSubclassProc(h,msg,w,l);
}
void StudioUI::hint(int id,const wchar_t* text){
    auto ctrl=GetDlgItem(window,id);
    TOOLINFOW tool{TTTOOLINFOW_V2_SIZE};tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
    tool.hwnd=window;tool.uId=UINT_PTR(ctrl);tool.lpszText=const_cast<wchar_t*>(text);
    SendMessage(tip,TTM_ADDTOOLW,0,LPARAM(&tool));
    tool.uFlags=TTF_TRACK|TTF_ABSOLUTE;tool.uId=id;SendMessage(tip,TTM_ADDTOOLW,0,LPARAM(&tool));
    // A disabled child receives no mouse messages. Its parent owns the hover area in that state.
    tool.uFlags=TTF_SUBCLASS;tool.uId=0x10000+id;
    SendMessage(tip,TTM_ADDTOOLW,0,LPARAM(&tool));
    SetWindowSubclass(ctrl,focusHint,1,DWORD_PTR(tip));
}
void StudioUI::transportHelp(int id,const std::wstring& value){
    auto& current=id==ID_PLAY?playHelp:recordHelp;
    if(current==value)return;
    current=value;
    auto h=GetDlgItem(window,id);
    SetWindowTextW(h,current.c_str());
    TOOLINFOW t{TTTOOLINFOW_V2_SIZE};t.hwnd=window;t.lpszText=current.data();
    for(auto key:{UINT_PTR(h),UINT_PTR(id),UINT_PTR(0x10000+id)}){
        t.uId=key;t.uFlags=key==UINT_PTR(h)?TTF_IDISHWND|TTF_SUBCLASS:key==UINT_PTR(id)?TTF_TRACK|TTF_ABSOLUTE:TTF_SUBCLASS;
        SendMessage(tip,TTM_UPDATETIPTEXTW,0,LPARAM(&t));
    }
    IAccPropServices* props=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&props)))){
        props->SetHwndPropStr(h,DWORD(OBJID_CLIENT),CHILDID_SELF,PROPID_ACC_DESCRIPTION,current.c_str());
        props->Release();
    }
    NotifyWinEvent(EVENT_OBJECT_DESCRIPTIONCHANGE,h,OBJID_CLIENT,CHILDID_SELF);
}
void StudioUI::init(HWND h){
    window=h;
    auto addControl=[&](int id,const wchar_t* cls,DWORD style){
        CreateWindowExW(0,cls,L"",WS_CHILD|WS_TABSTOP|style,0,0,0,0,h,
                        reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandle(nullptr),nullptr);
    };
    for(int i=0;i<8;++i){
        for(int bank:{ID_HEADER_MUTE,ID_HEADER_SOLO,ID_HEADER_ARM,ID_CARD_MUTE,ID_CARD_SOLO})
            addControl(bank+i,L"BUTTON",BS_AUTOCHECKBOX|BS_PUSHLIKE);
        for(int bank:{ID_GAIN_VALUE,ID_PAN_VALUE})
            CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_NOPREFIX|SS_CENTERIMAGE|SS_ENDELLIPSIS,
                            0,0,0,0,h,reinterpret_cast<HMENU>(INT_PTR(bank+i)),GetModuleHandle(nullptr),nullptr);
        addControl(ID_TRACK_MENU+i,L"BUTTON",BS_PUSHBUTTON);
        addControl(ID_CARD_PAN+i,TRACKBAR_CLASSW,TBS_HORZ|TBS_NOTICKS);
        for(int bank:{ID_FADER,ID_CARD_PAN})
            SetWindowSubclass(GetDlgItem(h,bank+i),ink::paintSlider,1,0);
    }
    addControl(ID_INSPECT_MUTE,L"BUTTON",BS_AUTOCHECKBOX|BS_PUSHLIKE);
    addControl(ID_INSPECT_SOLO,L"BUTTON",BS_AUTOCHECKBOX|BS_PUSHLIKE);
    ink::style(h);fonts(GetDpiForWindow(h));
    tip=CreateWindowEx(WS_EX_TOPMOST,TOOLTIPS_CLASS,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,h,nullptr,GetModuleHandle(nullptr),nullptr);
    IAccPropServices* props=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&props)))){
        for(auto [id,name]:{std::pair{ID_TEMPO,L"Темп проекта, от 40 до 240 BPM"},{ID_GRID,L"Сетка нот · стрелки, Enter и Delete"},{ID_TIMELINE,L"Таймлайн · выбор дорожки и курсора"},
            {ID_LEN,L"Длина ноты в шагах"},{ID_VELOCITY,L"Сила ноты Velocity"},{ID_INPUT,L"Аудиовход"},{ID_PORT,L"MIDI-вход"},
            {ID_OUTPUT,L"Аудиовыход"},{ID_NAME,L"Название дорожки"},{ID_DB,L"Громкость в децибелах"},{ID_PAN,L"Панорама"},
            {ID_TYPE,L"Тип новой дорожки"},{ID_SOUND,L"Тембр"},{ID_FX_A,L"Вариант A"},{ID_FX_B,L"Вариант B"},{ID_PARAM,L"Параметр эффекта"},
            {ID_FADEMS,L"Длительность фейда в миллисекундах"},{ID_PREVIEW,L"Форма волны выбранного клипа"}})
            props->SetHwndPropStr(GetDlgItem(h,id),DWORD(OBJID_CLIENT),CHILDID_SELF,PROPID_ACC_NAME,name);
        props->Release();
    }
    hint(ID_PLAY,L"Воспроизведение · Пробел");hint(ID_STOP,L"Остановить воспроизведение или запись");
    hint(ID_RECORD,L"Запись · подготовьте дорожку кнопкой R.");
    hint(ID_UNDO,L"Отменить · Ctrl+Z");hint(ID_REDO,L"Повторить · Ctrl+Y");
    hint(ID_INSPECT,L"Показать или свернуть инспектор · F4");hint(ID_FXTAB,L"Эффекты выбранной дорожки");
}
void StudioUI::paint(HDC dc) const {
    RECT r;GetClientRect(window,&r);ink::fill(dc,r,ink::panel);
    int head=toolbarEnd>128?60:42, trans=toolbarEnd>128?64:40;
    ink::fill(dc,{0,px(head),r.right,px(head+trans)},ink::canvas);
    ink::fill(dc,{0,px(panelTop)-1,r.right,px(panelTop)},ink::line);
    for(size_t i=0;i<mixerCards.size();++i){
        const auto& card=mixerCards[i];
        ink::fill(dc,card,ink::control);
        if(i==selectedCard)FrameRect(dc,&card,ink::brush(ink::mint));
    }
    if(sideX)ink::fill(dc,{px(sideX),px(toolbarEnd),px(sideX)+1,r.bottom-px(26)},ink::line);
    ink::fill(dc,{0,r.bottom-px(26),r.right,r.bottom-px(25)},ink::line);
}
void StudioUI::arrange(const Project& p,bool notesOpen,bool armed,bool fresh,size_t fxIndex){
    if(!window || p.tracks.empty())return;
    RECT r;GetClientRect(window,&r);
    int W=MulDiv(r.right,96,dpi),H=MulDiv(r.bottom,96,dpi);
    if(W<100 || H<100)return;
    const auto& t=p.tracks.at(p.selected);bool midi=t.kind!=Instrument::Audio;
    bool compact=H<640 || (W<=1280 && H<=800),drawer=W<=1280 || H<640,side=inspector&&!drawer;
    int head=compact?42:60,trans=compact?40:64,tools=compact?36:40;
    toolbarEnd=head+trans+tools;
    int pad=24,gap=8,b=compact?26:32;
    sideX=side?W-270:0;int area=side?sideX:W;
    bool dock=inspector&&drawer;
    int lowerHeight=std::clamp(H/3,compact?166:212,298);
    panelTop=H-30-lowerHeight;logicalWidth=W;
    mixerCards.clear();selectedCard=p.selected;
    std::set<int> next; HWND order=HWND_TOP;
    HDWP moves=BeginDeferWindowPos(84);
    auto place=[&](int id,int x,int y,int width,int height=0){
        auto c=GetDlgItem(window,id);if(!c || width<1)return;
        next.insert(id);int h=height?height:b;
        wchar_t cls[24]{};GetClassNameW(c,cls,24);
        int physicalHeight=px(!_wcsicmp(cls,L"ComboBox")?h+154:h);
        moves=DeferWindowPos(moves,c,order,px(x),px(y),px(width),physicalHeight,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        order=c;
    };
    auto text=[&](int id,const std::wstring& s){SetDlgItemTextW(window,id,s.c_str());};
    auto row=[&](int x,int y,std::initializer_list<std::pair<int,int>> ids){
        for(auto [id,w]:ids){place(id,x,y,w);x+=w+gap;}
    };
    int y=(head-b)/2;int right=W-pad, group=134+96+40+gap*2;
    place(ID_BRAND,pad,y,137);place(ID_PROJECT,pad+144,y,76);
    int nameX=pad+228;text(ID_PROJECTNAME,p.draft?L"Новый проект":p.manifest.stem().wstring());
    int nameWidth=right-group-gap-nameX;
    place(ID_PROJECTNAME,nameX,(head-38)/2,nameWidth,19);
    place(ID_SAVE_STATE,nameX,(head-38)/2+19,nameWidth,19);
    row(right-group,y,{{ID_AUDIOSET,134},{ID_EXPORT,96},{ID_INSPECT,40}});
    y=head+(trans-b)/2;
    bool narrowTransport=W<1020,locked=p.hasAudioClips();
    int clockWidth=narrowTransport?135:150;
    int x=pad;
    auto transport=[&](int id,int width){place(id,x,y,width);x+=width+gap;};
    if(!narrowTransport)transport(ID_START,84);
    transport(ID_STOP,40);transport(ID_PLAY,40);transport(ID_RECORD,40);
    transport(ID_CLOCK,clockWidth);transport(ID_TEMPO,48);
    text(ID_METER_TEXT,L"BPM   "+std::to_wstring(p.time.numerator)+L"/"+std::to_wstring(p.time.denominator));
    transport(ID_METER_TEXT,68);
    if(locked){
        text(ID_TEMPO_NOTE,L"Аудио · BPM заблокирован");
        transport(ID_TEMPO_NOTE,184);
    }
    transport(ID_LOOP,59);transport(ID_CLICK,52);
    if(x+102<=W-pad || !narrowTransport)transport(ID_COUNTIN,102);
    else place(ID_COUNTIN,W-pad-198,head+trans+(tools-b)/2,106);
    if(W-pad-x>138)place(ID_SOURCE,x,y,W-pad-x);
    if(narrowTransport)place(ID_START,W-pad-84,head+trans+(tools-b)/2,84);
    y=head+trans+(tools-b)/2;
    bool audioTools=!fresh && !midi && p.selectedClip() && !narrowTransport;
    row(pad,y,{{ID_ADD,111},{ID_IMPORT,120}});
    int toolX=pad+111+120+2*gap;
    if(audioTools && (lower!=Lower::Audio || dock)){
        row(toolX,y,{{ID_SPLIT,88},{ID_LEFT,92},{ID_RIGHT,101}});
        toolX+=88+92+101+3*gap;
    }
    row(toolX,y,{{ID_UNDO,38},{ID_REDO,38},{ID_SNAP,88},{ID_PREV,32},{ID_ZOUT,32},{ID_ZIN,32},{ID_NEXT,32}});
    int footer=H-26;place(ID_STATUS,pad,footer+2,W-pad*2-125,22);
    place(ID_FOOTER,W-pad-112,footer+2,112,22);
    bool blocked=!reason.empty();
    int banner=blocked?(compact?38:62):0;
    if(blocked){
        int start=panelTop-banner;
        if(fresh || p.emptyStudio)start=footer-banner-5;
        place(ID_OUTPUT_REASON,pad,start,area-2*pad-144,banner-2);
        text(ID_OUTPUT_REASON,L"  "+reason+(compact?L"\n  Ноты можно редактировать.":L"\n  Ноты можно редактировать. Для воспроизведения и записи нужен выход."));
        place(ID_CHOOSE_OUTPUT,area-pad-136,start+(banner-b)/2,136);
    }
    bool welcome=(fresh&&!inspector) || (p.emptyStudio && !devices);
    if(welcome){
        int x=W/6,cy=toolbarEnd+(footer-toolbarEnd)/3;
        text(ID_HEADLINE,L"Начните новую запись");text(ID_PROMPT,L"Подготовьте дорожку и выберите вход или откройте сохранённый проект.");
        place(ID_HEADLINE,x,cy,W-x-pad,32);place(ID_PROMPT,x,cy+37,W-x-pad,25);
        row(x,cy+70,{{ID_ADD,135},{ID_LOAD,150}});
    }else{
        int timelineHeight=panelTop-toolbarEnd-banner;
        int laneHeight=std::min(94,(timelineHeight-32)/int(p.tracks.size()));
        int gutterWidth=std::min(232,std::max(130,area/5));
        for(size_t i=0;i<p.tracks.size();++i){
            const auto& lane=p.tracks[i];
            int x=laneHeight>=63?12:gutterWidth-81;
            text(ID_TRACK_MENU+int(i),L"Меню дорожки · "+lane.name);
            int menuY=toolbarEnd+32+int(i)*laneHeight;
            int menuHeight=std::min(24,std::max(10,laneHeight-2));
            place(ID_TRACK_MENU+int(i),laneHeight>=63?gutterWidth-32:gutterWidth-108,
                  menuY+(laneHeight>=63?3:(laneHeight-menuHeight)/2),24,menuHeight);
            int height=std::clamp(laneHeight-2,12,23);
            int y=toolbarEnd+32+int(i)*laneHeight+(laneHeight>=63?laneHeight-height-5:(laneHeight-height)/2);
            for(auto [bank,caption]:{std::pair{ID_HEADER_MUTE,L"Mute"},{ID_HEADER_SOLO,L"Solo"},{ID_HEADER_ARM,L"Подготовка записи"}}){
                int id=bank+int(i);
                text(id,std::wstring(caption)+L" · "+lane.name);
                bool checked=bank==ID_HEADER_MUTE?lane.channel.mute:bank==ID_HEADER_SOLO?lane.channel.solo:(p.selected==i && armed);
                CheckDlgButton(window,id,checked?BST_CHECKED:BST_UNCHECKED);
                place(id,x,y,24,height);x+=26;
            }
        }
        place(ID_TIMELINE,0,toolbarEnd,area,timelineHeight);
        int top=panelTop+(compact?gap:14);
        row(pad,top,{{ID_EDITTAB,92},{ID_MIXER,76},{ID_FXTAB,50}});
        text(ID_CTITLE,t.name+(lower==Lower::Effects?L"  /  Эффекты":lower==Lower::Mixer?L"  /  Сведение":L""));
        int first=top+b+gap,step=b+gap;
        bool audioEditor=lower==Lower::Audio && !notesOpen && !midi && !t.clips.empty();
        bool mixer=lower==Lower::Mixer;
        if(!dock){
            int end=area-pad;
            if(audioEditor || mixer){
                end-=144;
                text(ID_DETAILS,mixer?L"Точные значения":L"Параметры клипа");
                place(ID_DETAILS,end,top,144);
                end-=gap;
            }
            if(mixer){
                if(mixDetails){
                    end-=269;
                    row(end,top,{{ID_DBLABEL,82},{ID_DB,58},{ID_PANLABEL,40},{ID_PAN,65}});
                    end-=gap;
                }
                if(end-pad-250>=145){end-=140;place(ID_MASTER,end,top,140);}
            }
            bool wideFx=lower==Lower::Effects && !compact && footer-first>=224 && t.channel.fx.size()<=4;
            if(lower==Lower::Effects && !wideFx){
                end-=136;
                place(ID_FXADD,end,top,136);
                end-=gap;
            }
            // Keep the clip tools when a single click selects a MIDI clip.
            if(midi && !notesOpen && !mixer && lower!=Lower::Effects){
                text(ID_PATTERN,L"+ Клип · такт "+std::to_wstring(1+p.time.beatAt(p.cursor)/p.time.numerator));
                end-=140;place(ID_PATTERN,end,top,140);end-=gap;
                if(p.patternConflict()){
                    end-=124;place(ID_EXISTING,end,top,124);end-=gap;
                    text(ID_CTITLE,t.name+L" · диапазон занят");
                }
            }
            if(wideFx)place(ID_CTITLE,pad,first,490);
            else if(!(notesOpen && !mixer && lower!=Lower::Effects && p.patternConflict()) && end-pad-250>64)place(ID_CTITLE,pad+250,top,end-pad-250-gap);
            if(mixer){
                int n=int(p.tracks.size()),cols=std::min(n,4),rows=(n+cols-1)/cols;
                int cardGap=compact?gap:16;
                int card=std::min(254,(area-pad*2-cardGap*(cols-1))/cols);
                int ch=std::min(190,(footer-first-gap*rows)/rows);
                for(int i=0;i<n;++i){
                    const auto& lane=p.tracks[i];
                    const auto& channel=lane.channel;
                    int x=pad+(card+cardGap)*(i%cols),y=first+(ch+gap)*(i/cols);
                    mixerCards.push_back({px(x),px(y),px(x+card),px(y+ch)});
                    int inset=ch>=174?12:6;
                    int key=ch>=174?32:22;
                    int title=ch<104?20:std::min(36,ch-78);
                    bool enabled=std::any_of(channel.fx.begin(),channel.fx.end(),[](const Slot& slot){return !slot.bypass;});
                    text(ID_STRIP+i,lane.name+(channel.fx.empty()?L"":enabled?L"  ·  FX":L"  ·  FX bypass"));
                    place(ID_STRIP+i,x+2,y+2,card-4,title);
                    auto slider=[&](int id,int maximum,int value,int left,int top,int width,int height){
                        auto control=GetDlgItem(window,id);
                        SendMessage(control,TBM_SETRANGE,FALSE,MAKELPARAM(0,maximum));
                        SendMessage(control,TBM_SETPOS,TRUE,value);
                        place(id,left,top,width,height);
                    };
                    std::wstring pan=channel.pan==0?L"C":(channel.pan<0?L"L ":L"R ")+std::to_wstring(std::abs(channel.pan));
                    text(ID_GAIN_VALUE+i,(ch>=174?L"Громкость   ":L"")+std::to_wstring(channel.db)+L" дБ");
                    text(ID_PAN_VALUE+i,L"Pan "+pan);
                    text(ID_FADER+i,L"Громкость · "+lane.name);
                    text(ID_CARD_PAN+i,L"Панорама · "+lane.name);
                    text(ID_CARD_MUTE+i,L"Mute · "+lane.name);
                    text(ID_CARD_SOLO+i,L"Solo · "+lane.name);
                    CheckDlgButton(window,ID_CARD_MUTE+i,channel.mute);
                    CheckDlgButton(window,ID_CARD_SOLO+i,channel.solo);
                    int inner=card-2*inset, left=x+inset;
                    int buttons=y+ch-key-inset;
                    if(ch>=174){
                        int level=y+title+6, balance=(level+buttons)/2;
                        place(ID_GAIN_VALUE+i,left,level,inner,20);
                        slider(ID_FADER+i,72,60+channel.db,left,level+21,inner,22);
                        place(ID_PAN_VALUE+i,left,balance,inner,20);
                        slider(ID_CARD_PAN+i,200,100+channel.pan,left,balance+21,inner,22);
                    }else{
                        // Two rows and high DPI share the same exact controls in the tab bar.
                        int level=y+title+2;
                        place(ID_GAIN_VALUE+i,left,level,58,20);
                        if(ch>=104){
                            slider(ID_FADER+i,72,60+channel.db,left+60,level,inner-60,21);
                            place(ID_PAN_VALUE+i,left,level+22,78,20);
                            slider(ID_CARD_PAN+i,200,100+channel.pan,left+80,level+22,inner-80,21);
                        }else{
                            place(ID_PAN_VALUE+i,left+60,level,inner-60,20);
                            if(ch<76){
                                place(ID_STRIP+i,x+2,y+2,card-86,title);
                                buttons=y+3;
                                left=x+card-78;
                            }
                        }
                    }
                    place(ID_CARD_MUTE+i,left,buttons,key+8,key);
                    place(ID_CARD_SOLO+i,left+key+14,buttons,key+8,key);
                }
            }else if(lower==Lower::Effects){
                const auto& chain=t.channel.fx;
                int count=int(chain.size()),available=area-2*pad;
                if(wideFx)first+=step;
                if(!count){
                    if(wideFx)place(ID_FXADD,pad+310,first,136);
                    text(ID_FXSTATUS,L"На этой дорожке пока нет эффектов");
                    place(ID_FXSTATUS,pad,first,wideFx?302:available);
                    text(ID_FXHELP,L"Нажмите «+ Добавить FX», чтобы выбрать EQ, Compressor или Delay. Исходная запись сохранится.");
                    place(ID_FXHELP,pad,first+step,available);
                }else{
                    int rows=(count+3)/4,cols=std::min(4,count);
                    int width=std::min(248,(available-gap*(cols-1)-(wideFx?144:0))/cols);
                    int height=std::min(62,(footer-first-step-4)/rows-gap);
                    int y=first;
                    if(height<46){
                        text(ID_CHAINLABEL,L"Цепочка FX");
                        row(pad,y,{{ID_CHAINLABEL,94},{ID_CHAIN,265}});
                        y+=step;
                    }else{
                        for(int i=0;i<count;++i){
                            const auto& f=chain[i];
                            auto name=f.type==Effect::EQ?L"EQ":f.type==Effect::Delay?L"Delay":L"Compressor";
                            auto unit=f.type==Effect::EQ?L" дБ":f.type==Effect::Delay?L" %":L" дБFS";
                            text(ID_FXSLOT+i,std::to_wstring(i+1)+L"   "+name+(f.bankB?L"   ·   B":L"   ·   A")+
                                 L"\n"+std::to_wstring(f.amount[f.bankB])+unit+(f.bypass?L"   ·   Bypass":L"   ·   Включён"));
                            place(ID_FXSLOT+i,pad+(i%cols)*(width+gap),first+(i/cols)*(height+gap),width,height);
                        }
                        y+=rows*(height+gap);
                    }
                    const auto& f=chain[std::min(fxIndex,chain.size()-1)];
                    text(ID_BYPASS,f.bypass?L"Включить":L"Bypass");
                    auto selected=f.type==Effect::EQ?L"EQ":f.type==Effect::Delay?L"Delay":L"Compressor";
                    text(ID_CTITLE,t.name+L"  /  "+selected+(f.bypass?L" · Bypass":L""));
                    if(wideFx){
                        row(pad+504,first-step,{{ID_BYPASS,86},{ID_FX_A,36},{ID_FX_B,36},{ID_FXRESET,68}});
                        place(ID_FXADD,pad+cols*(width+gap),first+(height-b)/2,136);
                        row(pad,y,{{ID_PARAMLABEL,147},{ID_PARAM,69},{ID_FXUP,85},{ID_FXDOWN,85},{ID_FXDEL,78}});
                    }else row(pad,y,{{ID_PARAMLABEL,147},{ID_PARAM,69},{ID_BYPASS,86},{ID_FX_A,36},{ID_FX_B,36},
                               {ID_FXRESET,68},{ID_FXUP,85},{ID_FXDOWN,85},{ID_FXDEL,78}});
                    if(footer-y>=2*step){
                        text(ID_FXHELP,L"A и B хранят свои настройки. Bypass отключает выбранный эффект. Порядок обработки — слева направо.");
                        place(ID_FXHELP,pad,y+step,available);
                    }
                }
            }else if(notesOpen){
                int bottom=footer-step-4;
                place(ID_GRID,pad,first,std::min(area-pad*2,t.kind==Instrument::Drums?860:1080),bottom-first-4);
                bool tight=area<970;
                auto bar=[&](unsigned frame){return std::to_wstring(1+p.time.beatAt(frame)/p.time.numerator);};
                auto conflict=p.patternConflict();
                auto c=p.selectedClip();
                bool emptyHere=c && c==conflict && c->notes.empty();
                text(ID_PATTERN,L"+ Клип · такт "+bar(p.cursor)+(emptyHere?L" занят":L""));
                row(pad,bottom,{{ID_BARBACK,56},{ID_BARFORWARD,56},{ID_DOWN,50},{ID_UP,50},{ID_QUANT,68},{ID_PATTERN,emptyHere?184:135},
                              {ID_PORTHELP,tight?106:141},{ID_VELOCITY,42},{ID_LEN,38}});
                std::wstring title=t.name+(t.kind==Instrument::Drums?L"  /  Шаги":L"  /  Piano roll")+L" · 1/16";
                if(c && c->notes.empty())title=L"Пустой клип · такт "+bar(c->start);
                if(conflict){
                    text(ID_EXISTING,L"Выбрать клип");
                    place(ID_EXISTING,area-pad-124,top,124);
                    place(ID_CTITLE,pad+250,top,area-2*pad-386);
                    if(!emptyHere)
                        title=L"Такт "+bar(std::max(conflict->start,p.cursor))+L" занят · "+t.name;
                }
                text(ID_CTITLE,title);
            }else if(t.clips.empty() && !side){
                text(ID_HEADLINE,armed?L"Дорожка готова к записи":L"Подготовка дорожки");
                place(ID_HEADLINE,pad,first,area-pad*2);
                row(pad,first+step,{{ID_INPUTLABEL,86},{midi?ID_PORT:ID_INPUT,std::min(335,area-330)},{ID_ARM,142}});
            }else if(!t.clips.empty()){
                int nextY=first;
                if(audioEditor){
                    int height=footer-first;
                    int reserve=clipDetails?step*2+56:step+40;
                    if(height-reserve>=44 && p.selectedClip()){
                        int waveHeight=std::min(76,height-reserve);
                        place(ID_PREVIEW,pad,first,std::min(746,area-pad*2),waveHeight);
                        nextY+=waveHeight+gap;
                    }
                    if(!clipDetails){
                        place(ID_BOUNDS,pad,nextY,area-pad*2,26);
                        nextY+=32;
                    }
                }
                row(pad,nextY,{{ID_SPLIT,92},{ID_LEFT,98},{ID_RIGHT,104},{ID_MOVE,89}});
                if(!midi)row(pad+423,nextY,{{ID_FADEIN,106},{ID_FADEOUT,96}});
                nextY+=step;
                if(!audioEditor || clipDetails){
                    row(pad,nextY,{{ID_BARLABEL,42},{ID_BAR,44},{ID_GO,112},{ID_END,145},{ID_CLEAR,89},{ID_CURSORLABEL,95},{ID_CURSOR,88}});
                    nextY+=step;
                    if(!midi)row(pad,nextY,{{ID_FADELABEL,65},{ID_FADEMS,48}});
                    int start=midi?pad:pad+136;
                    place(ID_INFO,start,nextY,area-pad-start,footer-nextY);
                }
            }
        }
        if(inspector && !devices){
            text(ID_INSPECT_MUTE,L"Mute");text(ID_INSPECT_SOLO,L"Solo");
            CheckDlgButton(window,ID_INSPECT_MUTE,t.channel.mute);
            CheckDlgButton(window,ID_INSPECT_SOLO,t.channel.solo);
            int x=side?sideX+120:W-pad-105, y=side?toolbarEnd+10:top;
            place(ID_INSPECT_MUTE,x,y,50);place(ID_INSPECT_SOLO,x+55,y,50);
        }
        if(inspector){
            int x=side?sideX+14:pad,iw=side?242:W-2*pad;
            int iy=side?toolbarEnd+10:first;
            if(side){
                text(ID_HEADLINE,devices?L"Аудиоустройства":L"Инспектор");
                place(ID_HEADLINE,x,iy,devices?iw:105);iy+=step;
            }
            if(devices){
                if(dock){
                    int half=(iw-gap)/2;
                    place(ID_INPUTLABEL,x,iy,half);place(midi?ID_PORT:ID_INPUT,x,iy+b,half);
                    place(ID_OUTPUTLABEL,x+half+gap,iy,half);place(ID_OUTPUT,x+half+gap,iy+b,half);
                    row(x,iy+step*2,{{ID_REFRESH,154},{ID_ARM,133},{ID_LEVELTITLE,96},{ID_PEAK,76}});
                }else{
                    for(auto id:{ID_INPUTLABEL,midi?ID_PORT:ID_INPUT,ID_OUTPUTLABEL,ID_OUTPUT,ID_REFRESH,ID_ARM,ID_LEVELTITLE,ID_PEAK})
                        {place(id,x,iy,iw);iy+=step;}
                    if(!midi)place(ID_METER,x,iy,iw,9);
                }
            }else if(dock){
                int col=(iw-gap*3)/4;
                for(auto [i,id]:{std::pair{0,ID_TRACKLABEL},{1,ID_NAMELABEL},{2,ID_INPUTLABEL},{3,ID_CLIPLABEL}})place(id,x+i*(col+gap),iy,col);
                for(auto [i,id]:{std::pair{0,ID_TRACK},{1,ID_NAME},{2,midi?ID_PORT:ID_INPUT},{3,ID_CLIPS}})place(id,x+i*(col+gap),iy+b,col);
                if(midi){
                    int controlsY=iy+step*2;
                    row(x,controlsY,{{ID_ARM,130},{ID_SOUND,155}});
                    int labelX=x+130+155+2*gap;
                    place(ID_REPLACE,labelX,controlsY,std::min(450,iw-(labelX-x)),44);
                }
                else row(x,iy+step*2,{{ID_ARM,130},{ID_LATLABEL,80},{ID_LATENCY,55},{ID_ALIGN,146},{ID_OPEN,110}});
            }else{
                for(auto id:{ID_TRACKLABEL,ID_TRACK,ID_NAMELABEL,ID_NAME,ID_INPUTLABEL,midi?ID_PORT:ID_INPUT,ID_ARM,ID_CLIPLABEL,ID_CLIPS}){
                    place(id,x,iy,iw);iy+=compact?27:34;
                }
                if(midi){place(ID_SOUND,x,iy,iw);iy+=step;place(ID_REPLACE,x,iy,iw,44);}
                else{row(x,iy,{{ID_LATLABEL,85},{ID_LATENCY,57}});iy+=step;row(x,iy,{{ID_ALIGN,133},{ID_OPEN,101}});}
            }
        }
    }
    HWND focused=GetFocus();
    bool lost=focused && IsChild(window,focused) && !next.count(GetDlgCtrlID(focused));
    for(HWND c=GetWindow(window,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT))
        if(!next.count(GetDlgCtrlID(c)) && (GetWindowLongPtr(c,GWL_STYLE)&WS_VISIBLE))ShowWindow(c,SW_HIDE);
    if(moves)EndDeferWindowPos(moves);

    for(int id:{ID_PLAY,ID_STOP,ID_RECORD,ID_UNDO,ID_REDO,ID_INSPECT,ID_FXTAB}){
        TOOLINFOW area{TTTOOLINFOW_V2_SIZE};area.hwnd=window;area.uId=0x10000+id;
        auto child=GetDlgItem(window,id);
        if(next.count(id)){
            GetWindowRect(child,&area.rect);
            MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&area.rect),2);
        }
        SendMessage(tip,TTM_NEWTOOLRECTW,0,LPARAM(&area));
    }
    if(lost)SetFocus(GetDlgItem(window,ID_INSPECT));
    InvalidateRect(window,nullptr,TRUE);
}
}

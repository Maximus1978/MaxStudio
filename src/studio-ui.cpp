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
    if(id>=ID_HEADER_MUTE && id<ID_CARD_PAN || id==ID_INSPECT_MUTE || id==ID_INSPECT_SOLO || id==ID_CLICK)
        active=SendMessage(item.hwndItem,BM_GETCHECK,0,0)==BST_CHECKED;
    bool primary=active || id==ID_PLAY || id==ID_EXPORT || id==IDOK;
    COLORREF bg=disabled?RGB(34,39,46):primary?mint:control;
    if(!disabled && (item.itemState&ODS_SELECTED))bg=RGB(79,125,122);
    HPEN pen=CreatePen(PS_SOLID,1,strip && active?mint:bg);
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
    if(id==ID_INSPECT){
        const int half=MulDiv(8,GetDpiForWindow(item.hwndItem),96);
        const int x=(r.right+r.left)/2,y=(r.top+r.bottom)/2;
        RECT outline{x-half,y-half+1,x+half+1,y+half};
        FrameRect(dc,&outline,brush(fg));
        fill(dc,{x+half/3,y-half+2,x+half/3+1,y+half-1},fg);
        glyph=L"";
    }
    auto oldFont=SelectObject(dc,reinterpret_cast<HFONT>(SendMessage(item.hwndItem,WM_GETFONT,0,0)));
    if(strip){
        int pad=MulDiv(10,GetDpiForWindow(item.hwndItem),96),height=r.bottom-r.top;
        RECT title={pad,0,r.right-pad,height<30?height:std::min(height/2,pad*3)};
        label(dc,title,strip->name,text);
        RECT values={pad,title.bottom,r.right-pad,std::min<LONG>(title.bottom+pad*3,r.bottom-2)};
        std::wstring detail=std::to_wstring(strip->channel.db)+L" дБ  ·  Pan "+std::to_wstring(strip->channel.pan);
        if(strip->channel.mute)detail+=L"  M";if(strip->channel.solo)detail+=L"  S";
        if(height>=pad*5)label(dc,values,detail,muted);
        if(height>=pad*10){
            bool enabled=std::any_of(strip->channel.fx.begin(),strip->channel.fx.end(),[](const Slot& s){return !s.bypass;});
            RECT fx={pad,values.bottom,r.right-pad,values.bottom+pad*2};
            label(dc,fx,strip->channel.fx.empty()?L"FX · нет":enabled?L"FX · включены":L"FX · bypass",muted);
        }
        fill(dc,{pad,r.bottom-3,pad+LONG((r.right-pad*2)*(strip->channel.db+60)/72),r.bottom-1},mint);
    }else {
        std::wstring visible=glyph?glyph:name;
        visible.erase(std::remove(visible.begin(),visible.end(),L'&'),visible.end());
        label(dc,r,visible,fg,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    if(item.itemState&ODS_FOCUS){InflateRect(&r,-3,-3);FrameRect(dc,&r,brush(primary?canvas:text));}
    SelectObject(dc,oldFont);return true;
}
INT_PTR colors(UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_CTLCOLORDLG)return INT_PTR(brush(panel));
    if(msg!=WM_CTLCOLORSTATIC && msg!=WM_CTLCOLOREDIT && msg!=WM_CTLCOLORLISTBOX && msg!=WM_CTLCOLORBTN)return 0;
    auto dc=reinterpret_cast<HDC>(w);auto h=reinterpret_cast<HWND>(l);
    bool field=msg==WM_CTLCOLOREDIT || msg==WM_CTLCOLORLISTBOX;
    auto id=GetDlgCtrlID(h);COLORREF bg=field?canvas:panel;
    if(id==ID_CLOCK || id==ID_TEMPO || id==ID_SOURCE)bg=canvas;
    SetBkColor(dc,bg);SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,IsWindowEnabled(h)?(id==ID_SOURCE || id==ID_MASTER?mint:text):muted);
    return INT_PTR(brush(bg));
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
StudioUI::~StudioUI(){if(normal)DeleteObject(normal);if(heading)DeleteObject(heading);}
void StudioUI::fonts(unsigned value){
    dpi=value;
    auto create=[&](int height,int weight){return CreateFontW(-px(height),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
    HFONT next=create(14,FW_NORMAL),bold=create(18,FW_SEMIBOLD);
    SendMessage(window,WM_SETFONT,WPARAM(next),FALSE);
    for(HWND c=GetWindow(window,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
        int id=GetDlgCtrlID(c);bool heavy=id==ID_BRAND || id==ID_CLOCK || id==ID_HEADLINE || id==ID_CTITLE || (id>=ID_STRIP && id<ID_STRIP+8);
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
void StudioUI::init(HWND h){
    window=h;
    auto addControl=[&](int id,const wchar_t* cls,DWORD style){
        CreateWindowExW(0,cls,L"",WS_CHILD|WS_TABSTOP|style,0,0,0,0,h,
                        reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandle(nullptr),nullptr);
    };
    for(int i=0;i<8;++i){
        for(int bank:{ID_HEADER_MUTE,ID_HEADER_SOLO,ID_HEADER_ARM,ID_CARD_MUTE,ID_CARD_SOLO})
            addControl(bank+i,L"BUTTON",BS_AUTOCHECKBOX|BS_PUSHLIKE);
        addControl(ID_CARD_PAN+i,TRACKBAR_CLASSW,TBS_HORZ|TBS_NOTICKS);
    }
    addControl(ID_INSPECT_MUTE,L"BUTTON",BS_AUTOCHECKBOX|BS_PUSHLIKE);
    addControl(ID_INSPECT_SOLO,L"BUTTON",BS_AUTOCHECKBOX|BS_PUSHLIKE);
    ink::style(h);fonts(GetDpiForWindow(h));
    tip=CreateWindowEx(WS_EX_TOPMOST,TOOLTIPS_CLASS,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,h,nullptr,GetModuleHandle(nullptr),nullptr);
    IAccPropServices* props=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&props)))){
        for(auto [id,name]:{std::pair{ID_GRID,L"Сетка нот · стрелки, Enter и Delete"},{ID_TIMELINE,L"Таймлайн · выбор дорожки и курсора"},
            {ID_LEN,L"Длина ноты в шагах"},{ID_VELOCITY,L"Сила ноты Velocity"},{ID_INPUT,L"Аудиовход"},{ID_PORT,L"MIDI-вход"},
            {ID_OUTPUT,L"Аудиовыход"},{ID_NAME,L"Название дорожки"},{ID_DB,L"Громкость в децибелах"},{ID_PAN,L"Панорама"},
            {ID_TYPE,L"Тип новой дорожки"},{ID_SOUND,L"Тембр"},{ID_BANK,L"Банк параметров A или B"},{ID_PARAM,L"Параметр эффекта"},
            {ID_FADEMS,L"Длительность фейда в миллисекундах"},{ID_PREVIEW,L"Форма волны выбранного клипа"}})
            props->SetHwndPropStr(GetDlgItem(h,id),DWORD(OBJID_CLIENT),CHILDID_SELF,PROPID_ACC_NAME,name);
        props->Release();
    }
    hint(ID_PLAY,L"Воспроизведение · Пробел");hint(ID_STOP,L"Остановить воспроизведение или запись");
    hint(ID_RECORD,L"Записать · R. Сначала создайте или подготовьте дорожку и выберите вход.");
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
void StudioUI::arrange(const Project& p,bool notesOpen,bool armed,bool fresh){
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
    place(ID_PROJECTNAME,nameX,y,right-group-gap-nameX);
    row(right-group,y,{{ID_AUDIOSET,134},{ID_EXPORT,96},{ID_INSPECT,40}});
    y=head+(trans-b)/2;row(pad,y,{{ID_START,84},{ID_STOP,40},{ID_PLAY,40},{ID_RECORD,40},{ID_CLOCK,144},{ID_TEMPO,112},
                        {ID_LOOP,63},{ID_CLICK,56},{ID_COUNTIN,112}});
    constexpr int transportWidth=84+40+40+40+144+112+63+56+112+9*8;
    place(ID_SOURCE,pad+transportWidth,y,W-pad*2-transportWidth);
    y=head+trans+(tools-b)/2;
    bool audioTools=!fresh && !midi && p.selectedClip() && W>=950;
    row(pad,y,{{ID_ADD,111},{ID_IMPORT,120}});
    int toolX=pad+111+120+2*gap;
    if(audioTools){
        row(toolX,y,{{ID_SPLIT,88},{ID_LEFT,92},{ID_RIGHT,101}});
        toolX+=88+92+101+3*gap;
    }
    row(toolX,y,{{ID_UNDO,38},{ID_REDO,38},{ID_SNAP,88},{ID_PREV,32},{ID_ZOUT,32},{ID_ZIN,32},{ID_NEXT,32}});
    int footer=H-26;place(ID_STATUS,pad,footer+2,W-pad*2-125,22);
    place(ID_FOOTER,W-pad-112,footer+2,112,22);
    bool welcome=fresh&&!inspector;
    if(welcome){
        int x=W/6,cy=toolbarEnd+(footer-toolbarEnd)/3;
        text(ID_HEADLINE,L"Начните новую запись");text(ID_PROMPT,L"Подготовьте дорожку и выберите вход или откройте сохранённый проект.");
        place(ID_HEADLINE,x,cy,W-x-pad,32);place(ID_PROMPT,x,cy+37,W-x-pad,25);
        row(x,cy+70,{{ID_ADD,135},{ID_LOAD,150}});
    }else{
        int timelineHeight=panelTop-toolbarEnd;
        int laneHeight=std::min(94,(timelineHeight-32)/int(p.tracks.size()));
        int gutterWidth=std::min(232,std::max(130,area/5));
        for(size_t i=0;i<p.tracks.size();++i){
            const auto& lane=p.tracks[i];
            int x=laneHeight>=63?12:gutterWidth-81;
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
        bool waveTitle=!dock && lower==Lower::Audio && !notesOpen && audioTools && footer-first>=step*2+146;
        if(!dock && !waveTitle)place(ID_CTITLE,pad+250,top,area-pad*2-250);
        if(!dock){
            if(lower==Lower::Mixer){
                int n=int(p.tracks.size()),cols=std::min(n,4),rows=(n+cols-1)/cols;
                int cardGap=compact?gap:16;
                int card=std::min(254,(area-pad*2-cardGap*(cols-1))/cols);
                int ch=std::min(190,(footer-first-step-4)/rows);
                for(int i=0;i<n;++i){
                    text(ID_STRIP+i,p.tracks[i].name+L" · "+std::to_wstring(p.tracks[i].channel.db)+L" дБ");
                    int x=pad+(card+cardGap)*(i%cols),y=first+(ch+3)*(i/cols);
                    int toggles=std::min(25,ch/2);
                    int bottom=y+ch-toggles;
                    bool fader=ch>=64;
                    mixerCards.push_back({px(x),px(y),px(x+card),px(y+ch)});
                    // A separate painted background keeps native sibling controls unobscured.
                    place(ID_STRIP+i,x+1,y+1,card-2,ch-toggles-(fader?22:1)-1);
                    if(fader){
                        auto level=GetDlgItem(window,ID_FADER+i);
                        SendMessage(level,TBM_SETRANGE,FALSE,MAKELPARAM(0,72));
                        SendMessage(level,TBM_SETPOS,TRUE,60+p.tracks[i].channel.db);
                        place(ID_FADER+i,x+8,bottom-21,card-16,18);
                    }
                    const auto& lane=p.tracks[i];
                    text(ID_CARD_MUTE+i,L"Mute · "+lane.name);
                    text(ID_CARD_SOLO+i,L"Solo · "+lane.name);
                    text(ID_CARD_PAN+i,L"Pan · "+lane.name);
                    CheckDlgButton(window,ID_CARD_MUTE+i,lane.channel.mute);
                    CheckDlgButton(window,ID_CARD_SOLO+i,lane.channel.solo);
                    auto pan=GetDlgItem(window,ID_CARD_PAN+i);
                    SendMessage(pan,TBM_SETRANGE,FALSE,MAKELPARAM(0,200));
                    SendMessage(pan,TBM_SETPOS,TRUE,lane.channel.pan+100);
                    place(ID_CARD_PAN+i,x+8,bottom-2,card-68,toggles);
                    place(ID_CARD_MUTE+i,x+card-55,bottom-2,24,toggles);
                    place(ID_CARD_SOLO+i,x+card-29,bottom-2,24,toggles);

                }
                row(pad,footer-step,{{ID_DBLABEL,82},{ID_DB,58},{ID_PANLABEL,40},{ID_PAN,65},{ID_MUTE,62},{ID_SOLO,55},{ID_MASTER,135}});
            }else if(lower==Lower::Effects){
                int fxY=first;
                if(!t.channel.fx.empty() && footer-first>=int((t.channel.fx.size()+3)/4+2)*step){
                    int count=int(t.channel.fx.size()),cols=std::min(4,count);
                    int width=std::min(245,(area-2*pad-gap*(cols-1))/cols);
                    for(int i=0;i<count;++i){
                        const auto& slot=t.channel.fx[i];
                        auto name=slot.type==Effect::EQ?L"EQ":slot.type==Effect::Delay?L"Delay":L"Compressor";
                        text(ID_FXSLOT+i,std::to_wstring(i+1)+L"   "+name+(slot.bankB?L"  ·  B":L"  ·  A")+(slot.bypass?L"  /  bypass":L""));
                        place(ID_FXSLOT+i,pad+(i%cols)*(width+gap),first+(i/cols)*step,width);
                    }
                    fxY+=((count+cols-1)/cols)*step;
                }
                row(pad,fxY,{{ID_CHAINLABEL,93},{ID_CHAIN,174},{ID_BYPASS,78},{ID_BANK,56},{ID_FXUP,66},{ID_FXDOWN,66},{ID_FXRESET,65}});
                row(pad,fxY+step,{{ID_ADDTYPE,134},{ID_FXADD,64},{ID_FXDEL,82},{ID_PARAMLABEL,150},{ID_PARAM,72}});
            }else if(notesOpen){
                int bottom=footer-step-4;
                place(ID_GRID,pad,first,std::min(area-pad*2,t.kind==Instrument::Drums?860:1080),bottom-first-4);
                row(pad,bottom,{{ID_BARBACK,56},{ID_BARFORWARD,56},{ID_DOWN,50},{ID_UP,50},{ID_QUANT,68},{ID_PATTERN,65},{ID_PORTHELP,145},{ID_VELOCITY,42},{ID_LEN,38}});
                text(ID_CTITLE,t.name+L"  /  "+(t.kind==Instrument::Drums?L"Шаги":L"Piano roll")+L" · 1/16");
            }else if(t.clips.empty() && !side){
                text(ID_HEADLINE,armed?L"Дорожка готова к записи":L"Подготовка дорожки");
                place(ID_HEADLINE,pad,first,area-pad*2);
                row(pad,first+step,{{ID_INPUTLABEL,86},{midi?ID_PORT:ID_INPUT,std::min(335,area-330)},{ID_ARM,142}});
            }else if(!t.clips.empty()){
                int nextY=first;
                if(waveTitle){
                    text(ID_CTITLE,t.name+L"  /  Редактор клипа");
                    place(ID_CTITLE,pad,first,area-pad*2);
                    nextY+=54;
                }
                if(!midi && footer-first>=step*2+52){
                    int waveHeight=std::min(76,footer-nextY-step*2-16);
                    place(ID_PREVIEW,pad,nextY,std::min(746,area-pad*2),waveHeight);
                    nextY+=waveHeight+gap;
                }
                row(pad,nextY,{{ID_BARLABEL,42},{ID_BAR,44},{ID_GO,112},{ID_END,145},{ID_CLEAR,89},{ID_CURSORLABEL,95},{ID_CURSOR,88}});
                nextY+=b+3;
                if(audioTools)row(pad,nextY,{{ID_MOVE,82},{ID_FADELABEL,65},{ID_FADEMS,40},{ID_FADEIN,100},{ID_FADEOUT,85}});
                else row(pad,nextY,{{ID_MOVE,82},{ID_LEFT,92},{ID_RIGHT,101},{ID_SPLIT,88},{ID_FADELABEL,65},{ID_FADEMS,40},{ID_FADEIN,100},{ID_FADEOUT,85}});
                nextY+=b+3;
                if(nextY+16<=footer)place(ID_INFO,pad,nextY,area-pad*2,footer-nextY);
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

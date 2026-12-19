#pragma once
// Native first-run UI. The client supplies the matching-release data-only validator.
// No external installer, file search, shell execution or copies of selected resources.
#include <windows.h>
#include <commdlg.h>
#include <string>
#include <vector>

namespace art_setup {
struct Source {
    const wchar_t* label;
    const wchar_t* pattern;
    bool (*validate)(const std::wstring&);
};
using Paths = std::vector<std::wstring>;

namespace detail {
constexpr int inputBase=210, browseBase=230, message=250, remember=251, builtIn=252, reset=253;
constexpr wchar_t key[]=L"Software\\CodaLilitari\\ClassicClients\\Artwork";
struct Choice {
    const wchar_t *profile, *title, *description;
    const std::vector<Source>& inputs;
    bool change;
    Paths paths;
    bool missing=false;
};

// The value holds one absolute filename per slot. '|' cannot occur in a
// Win32 filename. Empty slots mean that the corresponding built-in art is used.
inline bool read(Choice& c) {
    HKEY k=nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,key,0,KEY_QUERY_VALUE,&k)!=ERROR_SUCCESS) return false;
    wchar_t data[2048]{};
    DWORD size=sizeof data,type=0;
    LONG result=RegQueryValueExW(k,c.profile,nullptr,&type,reinterpret_cast<BYTE*>(data),&size);
    RegCloseKey(k);
    if (result!=ERROR_SUCCESS || type!=REG_SZ || size<sizeof(wchar_t) ||
        size%sizeof(wchar_t) || data[size/sizeof(wchar_t)-1]) return false;
    std::wstring raw(data);
    size_t start=0;
    for (size_t i=0;i<c.inputs.size();++i) {
        size_t end=raw.find(L'|',start);
        if ((end==std::wstring::npos)!=(i+1==c.inputs.size())) return false;
        c.paths[i]=raw.substr(start,end-start);
        if (end!=std::wstring::npos) start=end+1;
    }
    return true;
}
inline bool save(const Choice& c,bool keep) {
    HKEY k=nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,key,0,nullptr,0,KEY_SET_VALUE,nullptr,&k,nullptr)!=ERROR_SUCCESS)
        return false;
    LONG err;
    if (keep) {
        std::wstring raw;
        for (size_t i=0;i<c.paths.size();++i) {
            if (i) raw+=L'|';
            raw+=c.paths[i];
        }
        err=RegSetValueExW(k,c.profile,0,REG_SZ,reinterpret_cast<const BYTE*>(raw.c_str()),
            static_cast<DWORD>((raw.size()+1)*sizeof(wchar_t)));
    } else err=RegDeleteValueW(k,c.profile);
    RegCloseKey(k);
    return err==ERROR_SUCCESS || (!keep && err==ERROR_FILE_NOT_FOUND);
}

inline bool matches(const Source& s,const std::wstring& path) {
    if (path.empty()) return true;
    if (path.size()<4 || path.size()>=MAX_PATH || path[1]!=L':' ||
        (path[2]!=L'\\' && path[2]!=L'/') || path.find(L'|')!=std::wstring::npos) return false;
    wchar_t root[]={path[0],L':',L'\\',0};
    UINT type=GetDriveTypeW(root);
    if (type!=DRIVE_FIXED && type!=DRIVE_CDROM && type!=DRIVE_REMOVABLE) return false;
    return s.validate && s.validate(path);
}
inline HWND add(HWND h,int id,LPCWSTR cls,LPCWSTR text,DWORD style,
                int x,int y,int width,int height,DWORD ex=0) {
    RECT rect{x,y,x+width,y+height};
    MapDialogRect(h,&rect);
    HWND w=CreateWindowExW(ex,cls,text,WS_CHILD|WS_VISIBLE|style,rect.left,rect.top,
        rect.right-rect.left,rect.bottom-rect.top,h,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr),nullptr);
    SendMessageW(w,WM_SETFONT,SendMessageW(h,WM_GETFONT,0,0),TRUE);
    return w;
}
inline std::wstring value(HWND h,int id) {
    wchar_t buf[MAX_PATH+2]{};
    GetDlgItemTextW(h,id,buf,MAX_PATH+2);
    std::wstring path(buf);
    if (path.size()>=2 && path.front()==L'"' && path.back()==L'"') path=path.substr(1,path.size()-2);
    return path;
}
inline void browse(HWND h,const Choice& c,int i) {
    const Source& s=c.inputs[i];
    std::wstring filter=s.label;
    filter+=L'\0'; filter+=s.pattern; filter+=L'\0';
    filter+=L"All files"; filter+=L'\0'; filter+=L"*.*"; filter+=L'\0';
    std::wstring title=std::wstring(L"Select the original ")+s.label;
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW of{};
    of.lStructSize=sizeof of; of.hwndOwner=h; of.lpstrTitle=title.c_str();
    of.lpstrFilter=filter.c_str(); of.lpstrFile=path; of.nMaxFile=MAX_PATH;
    of.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_EXPLORER;
    if (GetOpenFileNameW(&of)) {
        SetDlgItemTextW(h,inputBase+i,path);
        bool valid=matches(s,path);
        SetDlgItemTextW(h,message,valid?L"Matching version found. You can now use the selected artwork.":
            L"File did not match. Select the required version from a local drive or use built-in artwork.");
        if (valid) SendMessageW(h,WM_NEXTDLGCTL,reinterpret_cast<WPARAM>(GetDlgItem(h,IDOK)),TRUE);
    } else if (CommDlgExtendedError())
        SetDlgItemTextW(h,message,L"Could not open the picker. Paste a full local file path instead.");
}
inline void populate(HWND h,Choice& c) {
    std::wstring title=std::wstring(c.title)+L"  -  Artwork";
    SetWindowTextW(h,title.c_str());
    add(h,-1,L"STATIC",L"Choose artwork",SS_LEFT,12,10,318,11);
    add(h,-1,L"STATIC",c.description,SS_LEFT|SS_NOPREFIX,12,25,318,24);
    int y=52;
    for (int i=0;i<static_cast<int>(c.inputs.size());++i) {
        add(h,-1,L"STATIC",c.inputs[i].label,SS_LEFT|SS_NOPREFIX,12,y,315,11);
        HWND edit=add(h,inputBase+i,L"EDIT",c.paths[i].c_str(),ES_AUTOHSCROLL|WS_TABSTOP,
                      12,y+12,254,15,WS_EX_CLIENTEDGE);
        SendMessageW(edit,EM_SETLIMITTEXT,MAX_PATH+1,0);
        add(h,browseBase+i,L"BUTTON",i?L"Br&owse...":L"&Browse...",BS_PUSHBUTTON|WS_TABSTOP,271,y+11,59,17);
        y+=35;
    }
    add(h,message,L"STATIC",c.missing?
        L"Saved files are missing or do not match this version. Choose replacements or use built-in artwork.":
        L"Files stay on this PC. The client reads artwork only and never runs the original program.",
        SS_LEFT|SS_NOPREFIX,12,y,318,24);
    if (c.change) {
        add(h,reset,L"BUTTON",L"&Reset and ask on next launch",WS_TABSTOP|BS_PUSHBUTTON,12,y+23,165,18);
    } else {
        add(h,remember,L"BUTTON",L"&Remember my choice on this PC",BS_AUTOCHECKBOX|WS_TABSTOP,12,y+25,318,14);
        CheckDlgButton(h,remember,BST_CHECKED);
    }
    add(h,-1,L"STATIC",c.change?L"Changes take effect when you reopen the client.":
        L"To change this later, open Artwork in the client menu.",SS_LEFT,12,y+43,318,14);
    add(h,-1,L"STATIC",L"",SS_ETCHEDHORZ,0,y+61,342,1);
    add(h,builtIn,L"BUTTON",L"Use built-&in artwork",WS_TABSTOP|BS_DEFPUSHBUTTON,12,y+70,104,19);
    add(h,IDOK,L"BUTTON",L"&Use selected artwork",WS_TABSTOP|BS_PUSHBUTTON,122,y+70,113,19);
    add(h,IDCANCEL,L"BUTTON",c.change?L"Cancel":L"&Decide later",WS_TABSTOP|BS_PUSHBUTTON,241,y+70,89,19);
    int action=builtIn;
    for (const auto& path:c.paths) if (!path.empty()) action=IDOK;
    SendMessageW(h,DM_SETDEFID,action,0);
    SetFocus(GetDlgItem(h,c.missing?browseBase:action));
}
inline INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (msg==WM_INITDIALOG) {
        SetWindowLongPtrW(h,DWLP_USER,l);
        populate(h,*reinterpret_cast<Choice*>(l));
        return FALSE;
    }
    auto* c=reinterpret_cast<Choice*>(GetWindowLongPtrW(h,DWLP_USER));
    if (!c) return FALSE;
    if (msg==WM_CLOSE) {EndDialog(h,IDCANCEL); return TRUE;}
    if (msg!=WM_COMMAND) return FALSE;
    int id=LOWORD(w);
    if (id==IDCANCEL) {EndDialog(h,IDCANCEL); return TRUE;}
    if (id>=inputBase && id<inputBase+static_cast<int>(c->inputs.size()) && HIWORD(w)==EN_CHANGE) {
        SendMessageW(h,DM_SETDEFID,IDOK,0);
        SetDlgItemTextW(h,message,L"Choose Use selected artwork to check the file version.");
        return TRUE;
    }
    if (id>=browseBase && id<browseBase+static_cast<int>(c->inputs.size())) {
        browse(h,*c,id-browseBase); return TRUE;
    }
    if (c->change && id==reset) {
        if (!save(*c,false)) MessageBoxW(h,L"Unable to clear the saved artwork choice.",
                                        L"Artwork",MB_OK|MB_ICONWARNING);
        else EndDialog(h,IDCANCEL);
        return TRUE;
    }
    if (id!=IDOK && id!=builtIn) return FALSE;
    bool keep=c->change || IsDlgButtonChecked(h,remember)==BST_CHECKED;
    Paths selected(c->inputs.size());
    if (id==IDOK) {
        bool any=false;
        for (size_t i=0;i<selected.size();++i) {
            int control=inputBase+static_cast<int>(i);
            selected[i]=value(h,control);
            if (selected[i].empty()) continue;
            if (!matches(c->inputs[i],selected[i])) {
                std::wstring text=std::wstring(L"Check ")+c->inputs[i].label+
                    L". Choose the matching version on a local drive, or use built-in artwork.";
                SetDlgItemTextW(h,message,text.c_str()); SetFocus(GetDlgItem(h,control)); return TRUE;
            }
            any=true;
        }
        if (!any) {
            SetDlgItemTextW(h,message,L"Browse to an original file first, or choose Use built-in artwork.");
            SetFocus(GetDlgItem(h,browseBase)); return TRUE;
        }
    }
    c->paths=selected;
    if (!save(*c,keep)) MessageBoxW(h,L"Unable to save preferences. Your previous settings will apply next time.",
                                      L"Artwork",MB_OK|MB_ICONWARNING);
    EndDialog(h,id);
    return TRUE;
}
} // namespace detail

inline Paths choose(HWND owner,const wchar_t* profile,const wchar_t* title,const wchar_t* description,
                    const std::vector<Source>& inputs,bool change=false) {
    detail::Choice c{profile,title,description,inputs,change,Paths(inputs.size())};
    bool saved=detail::read(c);
    if (saved) {
        for (size_t i=0;i<inputs.size();++i) {
            if (!detail::matches(inputs[i],c.paths[i])) {
                c.paths[i].clear();
                c.missing=true;
            }
        }
        if (!change && !c.missing) return c.paths;
    } else c.paths=Paths(inputs.size());
    if (inputs.empty()) return {};
    auto previous=c.paths;
    struct alignas(4) Template {
        DLGTEMPLATE dialog;
        WORD menu,cls,caption,pointSize;
        wchar_t font[32];
    } t{};
    t.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_SETFONT|DS_CENTER;
    t.dialog.cx=342; t.dialog.cy=static_cast<short>(150+35*inputs.size());
    t.pointSize=9;
    lstrcpyW(t.font,L"MS Shell Dlg");
    auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.dialog,owner,detail::proc,
                                        reinterpret_cast<LPARAM>(&c));
    if (result==IDOK || result==detail::builtIn) return c.paths;
    return change?previous:Paths(inputs.size());
}
} // namespace art_setup

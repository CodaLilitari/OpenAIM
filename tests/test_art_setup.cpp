// Exercise the real dialog with a unique test preference and a fake validator.
// Never opens a shell picker, reads a vendor file or uses a client profile.
#include "art_setup.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace art_setup;
using namespace art_setup::detail;
std::wstring match, profile;
bool available=true;
enum class Step { defer, builtin, select, keep, reset, missing, skipSave, unexpected };
Step step;
bool visited;

void check(bool pass, int line) {
    if (!pass) {
        std::fprintf(stderr,"Artwork dialog check failed at line %d\n",line);
        std::exit(1);
    }
}
#define CHECK(test) check((test),__LINE__)

void CALLBACK exercise(HWND,UINT,UINT_PTR,DWORD) {
    HWND h=GetActiveWindow();
    if (!h || !GetDlgItem(h,inputBase)) return;
    visited=true;
    auto click=[&](int button){ SendDlgItemMessageW(h,button,BM_CLICK,0,0); };
    switch (step) {
    case Step::defer:
        click(IDCANCEL);
        break;
    case Step::builtin:
        CHECK(GetFocus()==GetDlgItem(h,builtIn));
        click(builtIn);
        break;
    case Step::select:
        SetDlgItemTextW(h,inputBase,(match+L".wrong").c_str());
        click(IDOK);
        CHECK(IsWindow(h) && value(h,message).find(L"Check ")==0);
        SetDlgItemTextW(h,inputBase,match.c_str());
        click(IDOK);
        break;
    case Step::keep:
        CHECK(value(h,inputBase)==match && GetFocus()==GetDlgItem(h,IDOK));
        CHECK(LOWORD(SendMessageW(h,DM_GETDEFID,0,0))==IDOK);
        click(IDOK);
        break;
    case Step::reset:
        CHECK(GetDlgItem(h,reset)!=nullptr);
        click(reset);
        break;
    case Step::missing:
        CHECK(value(h,inputBase).empty());
        CHECK(value(h,message).find(L"Saved files")==0);
        click(builtIn);
        break;
    case Step::skipSave:
        CheckDlgButton(h,remember,BST_UNCHECKED);
        SetDlgItemTextW(h,inputBase,match.c_str());
        click(IDOK);
        break;
    case Step::unexpected:
        CHECK(false);
    }
}

std::wstring run(Step action,bool change=false) {
    step=action;
    visited=false;
    auto chosen=choose(nullptr,profile.c_str(),L"Test",L"Test source",
        {{L"Fixture",L"*.dat",[](const std::wstring& path){ return available && path==match; }}},change);
    CHECK(visited==(action!=Step::unexpected));
    CHECK(chosen.size()==1);
    return chosen.front();
}
}

int main() {
    wchar_t root[MAX_PATH]{};
    CHECK(GetWindowsDirectoryW(root,MAX_PATH)>0);
    match=std::wstring(root)+L"\\Example file \u00f8.dat";
    profile=L"DialogTest-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount());
    UINT_PTR timer=SetTimer(nullptr,0,75,exercise);
    CHECK(timer!=0);
    CHECK(run(Step::defer).empty());
    CHECK(run(Step::skipSave)==match);
    CHECK(run(Step::builtin).empty());
    CHECK(run(Step::unexpected).empty());
    CHECK(run(Step::select,true)==match);
    CHECK(run(Step::unexpected)==match);
    CHECK(run(Step::keep,true)==match);
    CHECK(run(Step::defer,true)==match);
    available=false;
    CHECK(run(Step::missing).empty());
    CHECK(run(Step::unexpected).empty());
    run(Step::reset,true);
    CHECK(run(Step::defer).empty());
    KillTimer(nullptr,timer);
    std::puts("Artwork dialog passed: defer, one run, builtin, wrong file, save, default, cancel, missing, reset.");
}

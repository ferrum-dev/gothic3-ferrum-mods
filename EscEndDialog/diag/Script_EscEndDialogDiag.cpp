// Diagnostic-only Gothic 3 script DLL, version 2.
// It changes NO game behaviour: every hook logs and then calls the original function unchanged.
// Log file: EscEndDialog_debug.log in the game's working directory.
//
// Findings so far (Game.dll 15.01.2022, GFC.dll):
//  - The dialog choice menu is the internal class gCHUDListCtrlDialog (vtable RVA 0x2D5E14), not gCDialogManagerCtrl.
//  - Its notify handler (RVA 0x9EE00) reacts only to code -114 (LVN_ITEMACTIVATE) and calls
//    vtable slot 0x108 (RVA 0x9EE20) with NMITEMACTIVATE.lParam (+0x28) = gCInfo_PS*,
//    which calls gCInfoManager_PS::ExecuteDialogInfo(info) via this+0x10.
//  - The "End" entry is a normal gCInfo_PS named BPANKRATZ30 (text "Закончить", type 3).
//  - CFFGFCDialog::WindowProc: WM_COMMAND IDOK -> vtable 0x110, IDCANCEL -> vtable 0x114.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>

namespace
{

FILE *g_pLog = nullptr;
GEU32 g_uGameBase = 0;
GEU32 g_uGfcBase = 0;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
}

char const *ToUtf8(bCUnicodeString const &a_str)
{
    static char s_Buffer[1024];
    s_Buffer[0] = 0;
    GELPCUnicodeChar p = a_str;
    if (p)
        ::WideCharToMultiByte(CP_UTF8, 0, p, -1, s_Buffer, sizeof(s_Buffer), nullptr, nullptr);
    return s_Buffer;
}

void DescribeInfo(char const *a_strPrefix, gCInfo_PS *a_pInfo)
{
    if (!a_pInfo)
    {
        Log("%s <null>", a_strPrefix);
        return;
    }
    bCString const &strName = a_pInfo->Name;
    Log("%s info=%p name='%s' type=%d text='%s'", a_strPrefix, a_pInfo, strName.GetText(),
        static_cast<GEInt>(a_pInfo->Type.GetValue()), ToUtf8(a_pInfo->GetDialogDescription()));
}

// vtable of an object, as "Game+RVA" / "GFC+RVA" / absolute
void VtblName(void *a_pObject, char *a_strOut, size_t a_uSize)
{
    GEU32 uVtbl = a_pObject ? *reinterpret_cast<GEU32 *>(a_pObject) : 0;
    if (g_uGameBase && uVtbl >= g_uGameBase && uVtbl < g_uGameBase + 0x500000)
        std::snprintf(a_strOut, a_uSize, "Game+%X%s", uVtbl - g_uGameBase,
                      (uVtbl - g_uGameBase) == 0x2D5E14 ? "(gCHUDListCtrlDialog)" : "");
    else if (g_uGfcBase && uVtbl >= g_uGfcBase && uVtbl < g_uGfcBase + 0x30000)
        std::snprintf(a_strOut, a_uSize, "GFC+%X", uVtbl - g_uGfcBase);
    else
        std::snprintf(a_strOut, a_uSize, "%08X", uVtbl);
}

GEBool IsInteresting(GEU32 a_uMsg)
{
    switch (a_uMsg)
    {
        case 0x0100: // WM_KEYDOWN
        case 0x0101: // WM_KEYUP
        case 0x0102: // WM_CHAR
        case 0x0104: // WM_SYSKEYDOWN
        case 0x0110: // WM_INITDIALOG
        case 0x0111: // WM_COMMAND
        case 0x004E: // WM_NOTIFY
        case 0x0087: // WM_GETDLGCODE
        case 0x0007: // WM_SETFOCUS
        case 0x0008: // WM_KILLFOCUS
            return GETrue;
    }
    return GEFalse;
}

// --- gCHUDListCtrlDialog notify handler (RVA 0x9EE00), __thiscall(wparam, NMHDR*, LRESULT*)
mCFunctionHook Hook_ListDlgNotify;
void GE_STDCALL ListDlgNotify(void *a_pThis, GEU32 a_uWParam, GEU8 *a_pHdr, GEU32 a_uResult)
{
    GEInt iCode = *reinterpret_cast<GEInt *>(a_pHdr + 8);
    GEInt iItem = *reinterpret_cast<GEInt *>(a_pHdr + 0xC);
    Log("ListDlgNotify this=%p code=%d item=%d", a_pThis, iCode, iItem);
    if (iCode == -114)
        DescribeInfo("  LVN_ITEMACTIVATE lParam:", *reinterpret_cast<gCInfo_PS **>(a_pHdr + 0x28));
    Hook_ListDlgNotify.GetOriginalFunction(&ListDlgNotify)(a_pThis, a_uWParam, a_pHdr, a_uResult);
}

// --- gCHUDListCtrlDialog "activate info" (RVA 0x9EE20), __thiscall(gCInfo_PS*)
mCFunctionHook Hook_ListDlgActivate;
void GE_STDCALL ListDlgActivate(void *a_pThis, gCInfo_PS *a_pInfo)
{
    Log("ListDlgActivate this=%p infoMgr(+10)=%p", a_pThis, *reinterpret_cast<void **>(static_cast<GEU8 *>(a_pThis) + 0x10));
    DescribeInfo("  info:", a_pInfo);
    Hook_ListDlgActivate.GetOriginalFunction(&ListDlgActivate)(a_pThis, a_pInfo);
}

// --- GFC window procedures, __thiscall(msg, wparam, lparam) -> GEInt
#define DEFINE_WNDPROC_HOOK(NAME)                                                                                      \
    mCFunctionHook Hook_##NAME;                                                                                        \
    GEInt GE_STDCALL NAME(void *a_pThis, GEU32 a_uMsg, GEU32 a_uWParam, GEU32 a_uLParam)                               \
    {                                                                                                                  \
        if (IsInteresting(a_uMsg))                                                                                     \
        {                                                                                                              \
            char strVtbl[64];                                                                                          \
            VtblName(a_pThis, strVtbl, sizeof(strVtbl));                                                               \
            Log(#NAME " this=%p vtbl=%s msg=0x%04X w=0x%08X l=0x%08X", a_pThis, strVtbl, a_uMsg, a_uWParam,          \
                a_uLParam);                                                                                            \
        }                                                                                                              \
        return Hook_##NAME.GetOriginalFunction(&NAME)(a_pThis, a_uMsg, a_uWParam, a_uLParam);                          \
    }

DEFINE_WNDPROC_HOOK(DialogWindowProc)
DEFINE_WNDPROC_HOOK(ViewWindowProc)
DEFINE_WNDPROC_HOOK(WndWindowProc)

// --- CFFGFCWnd::OnKeyDown, __thiscall(char, repcnt, flags)
mCFunctionHook Hook_WndOnKeyDown;
void GE_STDCALL WndOnKeyDown(void *a_pThis, GEU32 a_uChar, GEU32 a_uRep, GEU32 a_uFlags)
{
    char strVtbl[64];
    VtblName(a_pThis, strVtbl, sizeof(strVtbl));
    Log("CFFGFCWnd::OnKeyDown this=%p vtbl=%s char=0x%X rep=%u flags=0x%X", a_pThis, strVtbl, a_uChar, a_uRep,
        a_uFlags);
    Hook_WndOnKeyDown.GetOriginalFunction(&WndOnKeyDown)(a_pThis, a_uChar, a_uRep, a_uFlags);
}

// --- CFFGFCDialog::OnOK / OnCancel (base implementations)
mCFunctionHook Hook_DialogOnOK;
void GE_STDCALL DialogOnOK(void *a_pThis)
{
    char strVtbl[64];
    VtblName(a_pThis, strVtbl, sizeof(strVtbl));
    Log("CFFGFCDialog::OnOK this=%p vtbl=%s", a_pThis, strVtbl);
    Hook_DialogOnOK.GetOriginalFunction(&DialogOnOK)(a_pThis);
}
mCFunctionHook Hook_DialogOnCancel;
void GE_STDCALL DialogOnCancel(void *a_pThis)
{
    char strVtbl[64];
    VtblName(a_pThis, strVtbl, sizeof(strVtbl));
    Log("CFFGFCDialog::OnCancel this=%p vtbl=%s", a_pThis, strVtbl);
    Hook_DialogOnCancel.GetOriginalFunction(&DialogOnCancel)(a_pThis);
}

// --- CFFGFCListCtrl::SetSelectionMark, __thiscall(int) -> int
mCFunctionHook Hook_SetSelectionMark;
GEInt GE_STDCALL SetSelectionMark(void *a_pThis, GEInt a_iIndex)
{
    Log("CFFGFCListCtrl::SetSelectionMark this=%p index=%d", a_pThis, a_iIndex);
    return Hook_SetSelectionMark.GetOriginalFunction(&SetSelectionMark)(a_pThis, a_iIndex);
}

// --- gCInfoManager_PS::ExecuteDialogInfo, __thiscall(gCInfo_PS*) -> bool
mCFunctionHook Hook_ExecuteDialogInfo;
GEBool GE_STDCALL ExecuteDialogInfo(void *a_pThis, gCInfo_PS *a_pInfo)
{
    Log("ExecuteDialogInfo infoMgr=%p", a_pThis);
    DescribeInfo("  info:", a_pInfo);
    return Hook_ExecuteDialogInfo.GetOriginalFunction(&ExecuteDialogInfo)(a_pThis, a_pInfo);
}

template <typename F>
void HookThisCall(mCFunctionHook &a_Hook, GELPVoid a_pTarget, F a_pFunc, char const *a_strName)
{
    if (!a_pTarget)
    {
        Log("hook %s: target NOT FOUND", a_strName);
        return;
    }
    GEBool bOk = a_Hook.Prepare(a_pTarget, a_pFunc).ThisCall().Hook();
    Log("hook %s at %p: %s", a_strName, a_pTarget, bOk ? "ok" : "FAILED");
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("EscEndDialog_debug.log", "a");
    g_uGameBase = reinterpret_cast<GEU32>(::GetModuleHandleA("Game.dll"));
    g_uGfcBase = reinterpret_cast<GEU32>(::GetModuleHandleA("GFC.dll"));
    Log("==== Script_EscEndDialogDiag v2 loaded (diagnostic only) Game=%08X GFC=%08X ====", g_uGameBase, g_uGfcBase);

    HookThisCall(Hook_ListDlgNotify, reinterpret_cast<GELPVoid>(RVA_Game(0x9EE00)), &ListDlgNotify,
                 "gCHUDListCtrlDialog::Notify");
    HookThisCall(Hook_ListDlgActivate, reinterpret_cast<GELPVoid>(RVA_Game(0x9EE20)), &ListDlgActivate,
                 "gCHUDListCtrlDialog::Activate");
    HookThisCall(Hook_DialogWindowProc, GetProcAddress("GFC.dll", "?WindowProc@CFFGFCDialog@@MAEHIII@Z"),
                 &DialogWindowProc, "CFFGFCDialog::WindowProc");
    HookThisCall(Hook_ViewWindowProc, GetProcAddress("GFC.dll", "?WindowProc@CFFGFCView@@MAEHIII@Z"),
                 &ViewWindowProc, "CFFGFCView::WindowProc");
    HookThisCall(Hook_WndWindowProc, GetProcAddress("GFC.dll", "?WindowProc@CFFGFCWnd@@MAEHIII@Z"), &WndWindowProc,
                 "CFFGFCWnd::WindowProc");
    HookThisCall(Hook_WndOnKeyDown, GetProcAddress("GFC.dll", "?OnKeyDown@CFFGFCWnd@@UAEXIII@Z"), &WndOnKeyDown,
                 "CFFGFCWnd::OnKeyDown");
    HookThisCall(Hook_DialogOnOK, GetProcAddress("GFC.dll", "?OnOK@CFFGFCDialog@@UAEXXZ"), &DialogOnOK,
                 "CFFGFCDialog::OnOK");
    HookThisCall(Hook_DialogOnCancel, GetProcAddress("GFC.dll", "?OnCancel@CFFGFCDialog@@UAEXXZ"), &DialogOnCancel,
                 "CFFGFCDialog::OnCancel");
    HookThisCall(Hook_SetSelectionMark, GetProcAddress("GFC.dll", "?SetSelectionMark@CFFGFCListCtrl@@QAEHH@Z"),
                 &SetSelectionMark, "CFFGFCListCtrl::SetSelectionMark");
    HookThisCall(Hook_ExecuteDialogInfo,
                 PROC_Game("?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z"), &ExecuteDialogInfo,
                 "gCInfoManager_PS::ExecuteDialogInfo");

    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}

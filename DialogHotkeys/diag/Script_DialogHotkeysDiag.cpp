// Script_DialogHotkeysDiag.dll - diagnostic-only Gothic 3 script DLL for the planned DialogHotkeys mod.
// It changes NO game behaviour: hooks only write to the log and call the original function unchanged,
// the key polling only reads the engine keyboard.
// Log file: DialogHotkeys_debug.log in the game folder (overwritten at each start).
//
// Questions it answers:
//   1. Is the order of the rows on screen (gCHUDListCtrlDialog, filled through CFFGFCListCtrl::InsertItem)
//      the same as gCInfoManager_PS::GetAvailableInfo(i)?
//   2. Is the list object the same for every dialogue (pointer captured once) or created anew?
//   3. Do the keys 1..9 / NUM 1..9 reach the engine keyboard while the dialogue menu is open,
//      and which row would each key choose? (The player says whether the game itself did anything.)
//   4. Which row does a mouse click execute (ExecuteDialogInfo), compared with the row list.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "EscEndDialogLocate.h"

namespace
{

FILE *g_pLog = nullptr;
GEU32 g_uGameBase = 0;
GEU32 g_uListVtbl = 0; // absolute address of the gCHUDListCtrlDialog vtable (0 = not found)
void *g_pList = nullptr;              // last gCHUDListCtrlDialog seen in InsertItem/DeleteAllItems
gCInfoManager_PS *g_pMgr = nullptr;   // captured in ShowDialogManager

using FGetItemCount = GEInt(__thiscall *)(void const *);
using FGetItemData = void *(__thiscall *)(void const *, GEInt);
using FGetSelectionMark = GEInt(__thiscall *)(void const *);
FGetItemCount g_pGetItemCount = nullptr;
FGetItemData g_pGetItemData = nullptr;
FGetSelectionMark g_pGetSelectionMark = nullptr;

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
    static char s_Buffer[512];
    s_Buffer[0] = 0;
    GELPCUnicodeChar p = a_str;
    if (p)
        ::WideCharToMultiByte(CP_UTF8, 0, p, -1, s_Buffer, sizeof(s_Buffer), nullptr, nullptr);
    return s_Buffer;
}

char const *Str(bCString const &a_str)
{
    GELPCChar p = a_str.GetText();
    return p ? p : "";
}

void DescribeInfoBody(char const *a_strPrefix, gCInfo_PS *a_pInfo)
{
    if (!a_pInfo)
    {
        Log("%s <null>", a_strPrefix);
        return;
    }
    Log("%s info=%p name='%s' condType=%d sort=%u text='%s'", a_strPrefix, a_pInfo, Str(a_pInfo->Name),
        static_cast<GEInt>(a_pInfo->ConditionType.GetValue()), static_cast<GEU32>(a_pInfo->SortID),
        ToUtf8(a_pInfo->GetDialogDescription()));
}

void DescribeInfo(char const *a_strPrefix, gCInfo_PS *a_pInfo)
{
    __try
    {
        DescribeInfoBody(a_strPrefix, a_pInfo);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("%s <exception while describing %p>", a_strPrefix, a_pInfo);
    }
}

GEBool IsDialogList(void const *a_pList)
{
    __try
    {
        return a_pList && g_uListVtbl && *static_cast<GEU32 const *>(a_pList) == g_uListVtbl;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

// Rows as the screen shows them (list order).
void DumpRows(char const *a_strWhy)
{
    if (!IsDialogList(g_pList) || !g_pGetItemCount)
    {
        Log("  rows(%s): no dialogue list captured yet", a_strWhy);
        return;
    }
    GEInt iCount = -1, iSel = -1;
    __try
    {
        iCount = g_pGetItemCount(g_pList);
        iSel = g_pGetSelectionMark(g_pList);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("  rows(%s): exception reading the list", a_strWhy);
        return;
    }
    Log("  rows(%s): list=%p count=%d selectionMark=%d", a_strWhy, g_pList, iCount, iSel);
    for (GEInt i = 0; i < iCount && i < 30; i++)
    {
        void *pData = nullptr;
        __try
        {
            pData = g_pGetItemData(g_pList, i);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            Log("    row %d: exception", i);
            continue;
        }
        char strPrefix[32];
        std::snprintf(strPrefix, sizeof(strPrefix), "    row %d:", i);
        DescribeInfo(strPrefix, static_cast<gCInfo_PS *>(pData));
    }
}

// Entries in the order of gCInfoManager_PS::GetAvailableInfo.
void DumpAvailableBody(gCInfoManager_PS *a_pMgr)
{
    GEInt iCount = a_pMgr->GetAvailableInfoCount();
    Log("  available: count=%d running=%d", iCount, static_cast<GEInt>(static_cast<GEBool>(a_pMgr->IsRunning)));
    for (GEInt i = 0; i < iCount && i < 30; i++)
    {
        char strPrefix[32];
        std::snprintf(strPrefix, sizeof(strPrefix), "    avail %d:", i);
        DescribeInfo(strPrefix, a_pMgr->GetAvailableInfo(i));
    }
}

void DumpAvailable(gCInfoManager_PS *a_pMgr)
{
    if (!a_pMgr)
    {
        Log("  available: no info manager captured yet");
        return;
    }
    __try
    {
        DumpAvailableBody(a_pMgr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("  available: exception");
    }
}

// --- hooks (log only) ------------------------------------------------------------------------------------------

void NoteList(void *a_pThis, char const *a_strWhat)
{
    if (!IsDialogList(a_pThis))
        return;
    if (a_pThis != g_pList)
        Log("list: %s on dialogue list %p (previous %p)", a_strWhat, a_pThis, g_pList);
    g_pList = a_pThis;
}

mCFunctionHook Hook_InsertItem;
GEInt GE_STDCALL InsertItem(void *a_pThis, void const *a_pItem)
{
    NoteList(a_pThis, "InsertItem");
    return Hook_InsertItem.GetOriginalFunction(&InsertItem)(a_pThis, a_pItem);
}

mCFunctionHook Hook_DeleteAllItems;
void GE_STDCALL DeleteAllItems(void *a_pThis)
{
    NoteList(a_pThis, "DeleteAllItems");
    Hook_DeleteAllItems.GetOriginalFunction(&DeleteAllItems)(a_pThis);
}

mCFunctionHook Hook_ShowDialogManager;
void GE_STDCALL ShowDialogManager(gCInfoManager_PS *a_pThis)
{
    Hook_ShowDialogManager.GetOriginalFunction(&ShowDialogManager)(a_pThis);
    g_pMgr = a_pThis;
    Log("ShowDialogManager (menu shown)");
    DumpAvailable(a_pThis);
    DumpRows("after ShowDialogManager");
}

mCFunctionHook Hook_ExecuteDialogInfo;
GEBool GE_STDCALL ExecuteDialogInfo(gCInfoManager_PS *a_pThis, gCInfo_PS *a_pInfo)
{
    Log("ExecuteDialogInfo");
    DescribeInfo("  exec:", a_pInfo);
    DumpRows("at execute");
    return Hook_ExecuteDialogInfo.GetOriginalFunction(&ExecuteDialogInfo)(a_pThis, a_pInfo);
}

mCFunctionHook Hook_OnEndInfoManager;
void GE_STDCALL OnEndInfoManager(gCInfoManager_PS *a_pThis)
{
    Log("OnEndInfoManager (dialogue closed)");
    Hook_OnEndInfoManager.GetOriginalFunction(&OnEndInfoManager)(a_pThis);
}

// --- key polling (read only) -----------------------------------------------------------------------------------

struct SKey
{
    char const *strName;
    GEInt iRow;
    eCInpShared::eEKeyboardStateOffset enuKey;
    GEBool bDown;
};

SKey g_arrKeys[] = {
    {"1", 0}, {"2", 1}, {"3", 2}, {"4", 3}, {"5", 4}, {"6", 5}, {"7", 6}, {"8", 7}, {"9", 8},
    {"NUM 1", 0}, {"NUM 2", 1}, {"NUM 3", 2}, {"NUM 4", 3}, {"NUM 5", 4}, {"NUM 6", 5}, {"NUM 7", 6},
    {"NUM 8", 7}, {"NUM 9", 8}, {"SPACE", 0}, {"RETURN", 0},
};
GEInt const KEY_COUNT = static_cast<GEInt>(sizeof(g_arrKeys) / sizeof(g_arrKeys[0]));

GEBool KeyDown(eCInpShared::eEKeyboardStateOffset a_enuKey)
{
    __try
    {
        return eCApplication::GetInstance().GetKeyboard().KeyPressed(a_enuKey);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

GEInt ActivePage(GEBool *a_pMenuOpen)
{
    __try
    {
        gCGUIManager *pGui = gCSession::GetInstance().GetGUIManager();
        if (!pGui)
            return -1;
        *a_pMenuOpen = pGui->IsMenuOpen();
        return static_cast<GEInt>(pGui->GetActivePage());
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -2;
    }
}

void PollKeys()
{
    GEBool bMenu = GEFalse;
    GEInt iPage = -1;
    GEBool bPageRead = GEFalse;
    for (GEInt k = 0; k < KEY_COUNT; k++)
    {
        SKey &Key = g_arrKeys[k];
        if (static_cast<GEInt>(Key.enuKey) <= 0)
            continue;
        GEBool bDown = KeyDown(Key.enuKey);
        if (bDown && !Key.bDown)
        {
            if (!bPageRead)
            {
                iPage = ActivePage(&bMenu);
                bPageRead = GETrue;
            }
            // Outside dialogues only a short line, so normal play does not flood the log.
            if (iPage != gEGamePage_Dialog)
                Log("key %s down (page %d, menuOpen %d) - not a dialogue", Key.strName, iPage,
                    static_cast<GEInt>(bMenu));
            else
            {
                Log("key %s down in the dialogue (menuOpen %d) - the mod would choose row %d", Key.strName,
                    static_cast<GEInt>(bMenu), Key.iRow);
                DumpRows("key");
                DumpAvailable(g_pMgr);
            }
        }
        else if (!bDown && Key.bDown && iPage == gEGamePage_Dialog)
            Log("key %s up", Key.strName);
        Key.bDown = bDown;
    }
}

void ResolveKeys()
{
    __try
    {
        eCKeyboard &Keyboard = eCApplication::GetInstance().GetKeyboard();
        for (GEInt k = 0; k < KEY_COUNT; k++)
        {
            g_arrKeys[k].enuKey = Keyboard.GetKeyByName(bCString(g_arrKeys[k].strName));
            Log("key name '%s' -> engine key %d", g_arrKeys[k].strName, static_cast<GEInt>(g_arrKeys[k].enuKey));
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("keys: exception while resolving key names");
    }
}

class mCDialogHotkeysDiag : public eCEngineComponentBase
{
  public:
    virtual void Process(void);
    virtual ~mCDialogHotkeysDiag(void);

  private:
    static bTPropertyObject<mCDialogHotkeysDiag, eCEngineComponentBase> ms_PropertyObjectInstance_mCDialogHotkeysDiag;

  public:
    mCDialogHotkeysDiag(void);

  private:
    mCDialogHotkeysDiag(mCDialogHotkeysDiag const &);
    mCDialogHotkeysDiag const &operator=(mCDialogHotkeysDiag const &);
};

} // namespace

bTPropertyObject<mCDialogHotkeysDiag, eCEngineComponentBase>
    mCDialogHotkeysDiag::ms_PropertyObjectInstance_mCDialogHotkeysDiag(GETrue);

mCDialogHotkeysDiag::mCDialogHotkeysDiag(void)
{
    eCModuleAdmin::GetInstance().RegisterModule(*this);
}

mCDialogHotkeysDiag::~mCDialogHotkeysDiag(void)
{
}

void mCDialogHotkeysDiag::Process(void)
{
    static GEBool s_bResolved = GEFalse;
    if (!s_bResolved)
    {
        s_bResolved = GETrue;
        ResolveKeys();
    }
    PollKeys();
}

namespace
{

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

GEBool LocateSafe(escenddialog::locate::SImage const &a_Img, escenddialog::locate::SResult *a_pResult)
{
    __try
    {
        return escenddialog::locate::Locate(a_Img, a_pResult) ? GETrue : GEFalse;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

void Install()
{
    g_uGameBase = reinterpret_cast<GEU32>(::GetModuleHandleA("Game.dll"));
    escenddialog::locate::SResult Loc = {};
    escenddialog::locate::SImage const img =
        escenddialog::locate::ImageOfModule(reinterpret_cast<HMODULE>(g_uGameBase));
    if (g_uGameBase && img.uSize && LocateSafe(img, &Loc))
    {
        g_uListVtbl = g_uGameBase + Loc.uVtblList;
        Log("locate: gCHUDListCtrlDialog vtable Game+%X, click path Game+%X, list at view+%X", Loc.uVtblList,
            Loc.uActivate, Loc.uListOffset);
    }
    else
        Log("locate: FAILED (%s) - rows cannot be read", Loc.strError);

    g_pGetItemCount = reinterpret_cast<FGetItemCount>(GetProcAddress("GFC.dll", "?GetItemCount@CFFGFCListCtrl@@QBEHXZ"));
    g_pGetItemData = reinterpret_cast<FGetItemData>(GetProcAddress("GFC.dll", "?GetItemData@CFFGFCListCtrl@@QBEPAXH@Z"));
    g_pGetSelectionMark =
        reinterpret_cast<FGetSelectionMark>(GetProcAddress("GFC.dll", "?GetSelectionMark@CFFGFCListCtrl@@QBEHXZ"));
    Log("gfc: GetItemCount=%p GetItemData=%p GetSelectionMark=%p", g_pGetItemCount, g_pGetItemData,
        g_pGetSelectionMark);

    HookThisCall(Hook_InsertItem,
                 GetProcAddress("GFC.dll", "?InsertItem@CFFGFCListCtrl@@QAEHABUSFFGUIListCtrlItem@@@Z"), &InsertItem,
                 "CFFGFCListCtrl::InsertItem");
    HookThisCall(Hook_DeleteAllItems, GetProcAddress("GFC.dll", "?DeleteAllItems@CFFGFCListCtrl@@QAEXXZ"),
                 &DeleteAllItems, "CFFGFCListCtrl::DeleteAllItems");
    HookThisCall(Hook_ShowDialogManager, PROC_Game("?ShowDialogManager@gCInfoManager_PS@@IAEXXZ"), &ShowDialogManager,
                 "gCInfoManager_PS::ShowDialogManager");
    HookThisCall(Hook_ExecuteDialogInfo, PROC_Game("?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z"),
                 &ExecuteDialogInfo, "gCInfoManager_PS::ExecuteDialogInfo");
    HookThisCall(Hook_OnEndInfoManager, PROC_Game("?OnEndInfoManager@gCInfoManager_PS@@QAEXXZ"), &OnEndInfoManager,
                 "gCInfoManager_PS::OnEndInfoManager");

    static bCAccessorCreator s_Diag(bTClassName<mCDialogHotkeysDiag>::GetUnmangled());
    Log("component: key polling started");
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("DialogHotkeys_debug.log", "w");
    Log("==== Script_DialogHotkeysDiag loaded (log only, no behaviour change) ====");
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}

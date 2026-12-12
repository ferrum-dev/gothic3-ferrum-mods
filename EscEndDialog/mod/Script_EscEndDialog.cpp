// Script_EscEndDialog.dll - ESC in the dialogue choice menu executes the exit entry like a mouse click.
//
// How the game behaves without this mod (researched on Game.dll CP 1.75.14, 15.01.2022, by disassembly and
// diagnostic builds; the addresses below are of that file, since 1.1.0 they are found at start, see Locate.h):
//   On ESC the game calls a virtual method of gCHUDViewDialog2 (vtable RVA 0x2D0474, slot +0x10C,
//   code RVA 0x808B0). It scans the choice list (gCHUDListCtrlDialog at this+0x10) for the first entry whose
//   gCInfo_PS::ConditionType is End (51), Back (52) or BackPrevLevel (53) and only highlights it
//   (CFFGFCListCtrl::SetSelectionMark). Nothing is executed.
//   A mouse click on an entry ends in gCHUDListCtrlDialog's method at RVA 0x9EE20 (info), which calls
//   gCInfoManager_PS::ExecuteDialogInfo(info).
//
// What this mod does:
//   Replaces that one vtable slot with a wrapper: call the original (the game highlights the exit entry),
//   then, if the highlighted entry really is End/Back/BackPrevLevel, call the same method a mouse click calls.
//
// Safety: the code is found by RTTI class names, exact code patterns, the GFC.dll import names it calls and the
// ExecuteDialogInfo export (EscEndDialogLocate.h). If anything is missing or ambiguous, nothing is patched.
// Settings: Ini\EscEndDialog.ini, section [Main] (optional; without it the defaults = behaviour of internal v3).
// Log: EscEndDialog.log in the game folder (version, settings, install result and each ESC activation).

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "EscEndDialogLocate.h"
#include "EscEndDialogLogic.h"
#include "ScriptsMenuApi.h"
#include "SelfCheck.h"
#include "Version.h"

namespace
{

// Addresses of the game code, found at start by EscEndDialogLocate.h (RVAs relative to Game.dll).
// On CP 1.75.14 (15.01.2022) they are: view vtable 0x2D0474 slot +0x10C -> 0x808B0, list vtable 0x2D5E14
// slot +0x108 -> 0x9EE20, list at this+0x10.
escenddialog::locate::SResult g_Loc = {};

GEU32 g_uGameBase = 0;
FILE *g_pLog = nullptr;
escenddialog::SSettings g_Settings;
GEBool g_bHotkeyActive = GEFalse;           // an extra ExitHotkey is in use: the real ESC only highlights
escenddialog::SHotkeyPending g_HotkeyPending; // the next ESC comes from the hotkey

// Values the in-game scripts menu (Script_ScriptsMenu.dll, F10) edits directly; applied every frame.
bool g_bMenuEscInSubmenu = true;
bool g_bMenuUseHotkey = false;
int g_iMenuKey = 0x0E;      // engine key code; BACKSPACE is offered when only ESC is used
int g_iAppliedKey = -1;     // key code currently in use (-1 = none)
GEBool g_bMenuRegistered = GEFalse;

using FSelectExit = GEBool(__thiscall *)(void *);
using FActivate = void(__thiscall *)(void *, gCInfo_PS *);
using FGetSelectionMark = GEInt(__thiscall *)(void const *);
using FGetItemData = void *(__thiscall *)(void const *, GEInt);

FSelectExit g_pOriginalSelectExit = nullptr;
FActivate g_pActivate = nullptr;
FGetSelectionMark g_pGetSelectionMark = nullptr;
FGetItemData g_pGetItemData = nullptr;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
}

// Search inside __try: it only reads Game.dll, but a damaged image must disable the mod, not crash the game.
GEBool LocateSafe(escenddialog::locate::SImage const &a_Img, escenddialog::locate::SResult *a_pResult)
{
    __try
    {
        return escenddialog::locate::Locate(a_Img, a_pResult) ? GETrue : GEFalse;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        ::lstrcpynA(a_pResult->strError, "access violation while searching Game.dll", sizeof(a_pResult->strError));
        return GEFalse;
    }
}

// The logic header uses plain numbers; make sure they still match the SDK enum.
static_assert(escenddialog::ECondType_End == gEInfoCondType_End, "End");
static_assert(escenddialog::ECondType_Back == gEInfoCondType_Back, "Back");
static_assert(escenddialog::ECondType_BackPrevLevel == gEInfoCondType_BackPrevLevel, "BackPrevLevel");

// One-time runtime conflict check (first ESC: by then every other script DLL has installed its patches).
void RunSelfCheckOnce()
{
    static GEBool s_bDone = GEFalse;
    if (s_bDone)
        return;
    s_bDone = GETrue;
    if (!g_Settings.bSelfCheck)
    {
        Log("selfcheck: skipped (SelfCheck=false in Ini\\EscEndDialog.ini)");
        return;
    }

    Log("selfcheck: start (compares Game.dll and GFC.dll in memory with the files on disk)");
    using escenddialog::locate::FIND_EXIT_SCAN;
    using escenddialog::locate::ACTIVATE_SIZE;
    using escenddialog::locate::SELECT_EXIT_SIZE;
    selfcheck::SWatchedRange const arrGame[] = {
        {g_Loc.uSelectExit, g_Loc.uSelectExit + SELECT_EXIT_SIZE, "ESC handler gCHUDViewDialog2"},
        {g_Loc.uFindExit, g_Loc.uFindExit + FIND_EXIT_SCAN, "find-exit-entry code of the dialogue list"},
        {g_Loc.uActivate, g_Loc.uActivate + ACTIVATE_SIZE, "click path of the dialogue list"},
        {g_Loc.uVtblView, g_Loc.uVtblView + g_Loc.uSlotSelectExit + 4, "gCHUDViewDialog2 vtable"},
        {g_Loc.uVtblList, g_Loc.uVtblList + g_Loc.uSlotActivate + 4, "gCHUDListCtrlDialog vtable"},
        {g_Loc.uExecuteDialogInfo, g_Loc.uExecuteDialogInfo + 8,
         "gCInfoManager_PS::ExecuteDialogInfo (also used by mouse clicks, usually harmless)"},
    };
    int iGame = selfcheck::ScanModule(reinterpret_cast<HMODULE>(g_uGameBase), "Game", arrGame,
                                      sizeof(arrGame) / sizeof(arrGame[0]), g_Loc.uVtblView + g_Loc.uSlotSelectExit,
                                      &Log);

    HMODULE hGfc = ::GetModuleHandleA("GFC.dll");
    GEU32 uGfc = reinterpret_cast<GEU32>(hGfc);
    selfcheck::SWatchedRange const arrGfc[] = {
        {reinterpret_cast<GEU32>(g_pGetSelectionMark) - uGfc, reinterpret_cast<GEU32>(g_pGetSelectionMark) - uGfc + 8,
         "CFFGFCListCtrl::GetSelectionMark"},
        {reinterpret_cast<GEU32>(g_pGetItemData) - uGfc, reinterpret_cast<GEU32>(g_pGetItemData) - uGfc + 8,
         "CFFGFCListCtrl::GetItemData"},
    };
    int iGfc = hGfc ? selfcheck::ScanModule(hGfc, "GFC", arrGfc, 2, 0, &Log) : -1;

    if (iGame == 0 && iGfc == 0)
        Log("selfcheck: RESULT OK - no other mod modifies the code this mod uses");
    else
        Log("selfcheck: RESULT CHECK - see lines marked '!' above (Game=%d, GFC=%d)", iGame, iGfc);
}

// Replacement for gCHUDViewDialog2 vtable slot +0x10C (__thiscall, no args, returns bool).
// __fastcall with an unused EDX parameter has the same calling convention as __thiscall here.
GEBool __fastcall SelectExit(void *a_pThis, void * /*edx*/)
{
    RunSelfCheckOnce();

    GEBool bResult = g_pOriginalSelectExit(a_pThis);

    bool const bFromHotkey = g_HotkeyPending.Consume(::GetTickCount());
    if (!escenddialog::EscMayExecute(g_bHotkeyActive != GEFalse, bFromHotkey))
    {
        Log("ESC: ExitHotkey=%s is set - ESC only highlights, as without the mod", g_Settings.Hotkey.strName);
        return bResult;
    }

    void *pList = static_cast<GEU8 *>(a_pThis) + g_Loc.uListOffset;
    if (*reinterpret_cast<GEU32 const *>(pList) != g_uGameBase + g_Loc.uVtblList)
        return bResult;

    GEInt iIndex = g_pGetSelectionMark(pList);
    if (iIndex < 0)
        return bResult;

    gCInfo_PS *pInfo = static_cast<gCInfo_PS *>(g_pGetItemData(pList, iIndex));
    GEInt iCondType = pInfo ? static_cast<GEInt>(pInfo->ConditionType.GetValue()) : -1;
    switch (escenddialog::Decide(iCondType, g_Settings.bEscInSubmenu))
    {
    case escenddialog::EAction_NotExit:
        Log("ESC: selected row %d is not an exit entry (condType=%d), nothing done", iIndex, iCondType);
        return bResult;
    case escenddialog::EAction_SubmenuOff:
        Log("ESC: row %d is a submenu Back entry (condType=%d), EscInSubmenu=false - only highlighted", iIndex,
            iCondType);
        return bResult;
    case escenddialog::EAction_Execute:
        break;
    }

    bCString const &strName = pInfo->Name;
    Log("ESC: executing row %d '%s' (condType=%d)", iIndex, strName.GetText(), iCondType);
    g_pActivate(pList, pInfo);
    return bResult;
}

// --- Extra exit key (ExitHotkey). Same approach as other script mods (ItemMap, QuickLoot, TimeMultiplier...):
// an engine component polls the engine keyboard/mouse every frame (eCKeyboard::KeyPressed,
// eCMouse::ButtonPressed; key names via eCKeyboard::GetKeyByName). When the key is released while the dialogue or
// trade page is open, the mod hands the game an ESC key-up: gCGUIManager::HandleMessage(WM_KEYUP, VK_ESCAPE) is the
// game's own ESC path for GUI pages (disassembly: Game+0x7DE21 checks wParam == 1Bh and passes ESC to the open
// page). The rest is the proven ESC path above: the game highlights End/Back, the wrapper executes it. With an extra key the real ESC only
// highlights (as without the mod): only the ESC marked by the hotkey (g_HotkeyPending) may execute.
// Only exported functions are used here, no addresses.
eCInpShared::eEKeyboardStateOffset g_enuHotkey = static_cast<eCInpShared::eEKeyboardStateOffset>(0);
escenddialog::SHotkeyEdge g_HotkeyEdge;

// Plain function (no C++ objects) so the engine calls can be guarded by __try.
GEBool HotkeyDown()
{
    __try
    {
        if (g_Settings.Hotkey.eKind == escenddialog::EHotkey_Mouse)
            return eCApplication::GetInstance().GetMouse().ButtonPressed(static_cast<eCInpShared::eEMouseOffset>(
                eCInpShared::eEMouseOffset_Button0 + g_Settings.Hotkey.iMouseButton));
        return eCApplication::GetInstance().GetKeyboard().KeyPressed(g_enuHotkey);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

static_assert(gEGamePage_Trade == escenddialog::GAME_PAGE_TRADE, "gEGamePage_Trade");
static_assert(gEGamePage_Dialog == escenddialog::GAME_PAGE_DIALOG, "gEGamePage_Dialog");

// GUI manager if a page where the hotkey acts like ESC is open (dialogue or trade), else nullptr.
gCGUIManager *HotkeyGuiManager(GEInt *a_pPage)
{
    __try
    {
        gCGUIManager *pGui = gCSession::GetInstance().GetGUIManager();
        if (pGui && !pGui->IsMenuOpen())
        {
            *a_pPage = static_cast<GEInt>(pGui->GetActivePage());
            if (escenddialog::IsHotkeyPage(*a_pPage))
                return pGui;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return nullptr;
}

void SendEscKeyUp(gCGUIManager *a_pGui)
{
    __try
    {
        // lParam as Windows builds it for an ESC key-up: repeat 1, scan code 01h, previous state + transition
        a_pGui->HandleMessage(WM_KEYUP, VK_ESCAPE, static_cast<GEInt>(0xC0010001));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("hotkey: exception while passing ESC to the dialogue - ignored");
    }
}

void SyncMenuSettings();

class mCEscEndDialogHotkey : public eCEngineComponentBase
{
  public:
    virtual void Process(void);
    virtual ~mCEscEndDialogHotkey(void);

  private:
    static bTPropertyObject<mCEscEndDialogHotkey, eCEngineComponentBase>
        ms_PropertyObjectInstance_mCEscEndDialogHotkey;

  public:
    mCEscEndDialogHotkey(void);

  private:
    mCEscEndDialogHotkey(mCEscEndDialogHotkey const &);
    mCEscEndDialogHotkey const &operator=(mCEscEndDialogHotkey const &);
};

} // namespace

bTPropertyObject<mCEscEndDialogHotkey, eCEngineComponentBase>
    mCEscEndDialogHotkey::ms_PropertyObjectInstance_mCEscEndDialogHotkey(GETrue);

mCEscEndDialogHotkey::mCEscEndDialogHotkey(void)
{
    eCModuleAdmin::GetInstance().RegisterModule(*this);
}

mCEscEndDialogHotkey::~mCEscEndDialogHotkey(void)
{
}

void mCEscEndDialogHotkey::Process(void)
{
    SyncMenuSettings();
    if (!g_bHotkeyActive)
        return;

    GEBool bDown = HotkeyDown();
    GEInt iPage = -1;
    gCGUIManager *pGui = HotkeyGuiManager(&iPage);
    if (g_HotkeyEdge.Update(bDown != GEFalse, pGui != nullptr) && pGui)
    {
        bool const bDialog = iPage == escenddialog::GAME_PAGE_DIALOG;
        Log("hotkey: %s released in the %s - passing ESC to the game", g_Settings.Hotkey.strName,
            bDialog ? "dialogue" : "trade window");
        if (bDialog)
            g_HotkeyPending.Set(::GetTickCount()); // this ESC may execute End/Back
        SendEscKeyUp(pGui);
    }
}

namespace
{

// Resolves the configured key (ExitHotkey from the ini). Called after the ESC patch is installed.
void InstallHotkey()
{
    escenddialog::SHotkey const &h = g_Settings.Hotkey;
    switch (h.eKind)
    {
    case escenddialog::EHotkey_Esc:
        Log("hotkey: ExitHotkey=ESC - only the game's own ESC");
        return;
    case escenddialog::EHotkey_Invalid:
        Log("hotkey: ExitHotkey=%s is not allowed (left click selects, right click skips lines) - only ESC",
            h.strName);
        return;
    case escenddialog::EHotkey_Mouse:
        Log("hotkey: ExitHotkey=%s (mouse button %d) - in dialogues and trade it works like ESC; ESC only highlights",
            h.strName, h.iMouseButton);
        break;
    case escenddialog::EHotkey_Key:
    {
        eCKeyboard &Keyboard = eCApplication::GetInstance().GetKeyboard();
        g_enuHotkey = Keyboard.GetKeyByName(bCString(h.strName));
        eCInpShared::eEKeyboardStateOffset enuKey = g_enuHotkey;
        bCString strBack = Keyboard.GetKeyName(enuKey);
        if (static_cast<GEInt>(g_enuHotkey) <= 0 || strBack.CompareNoCase(h.strName) != 0)
        {
            Log("hotkey: ExitHotkey=%s is not a key name the engine knows (see the list in Ini\\EscEndDialog.ini) "
                "- only ESC",
                h.strName);
            return;
        }
        if (g_enuHotkey == eCInpShared::eEKeyboardStateOffset_ESC)
        {
            Log("hotkey: ExitHotkey=ESC - only the game's own ESC");
            return;
        }
        Log("hotkey: ExitHotkey=%s (engine key %d) - in dialogues and trade it works like ESC; ESC only highlights",
            h.strName, static_cast<GEInt>(g_enuHotkey));
        g_iAppliedKey = static_cast<GEInt>(g_enuHotkey);
        break;
    }
    }
    g_bHotkeyActive = GETrue;
}

// --- In-game scripts menu (Script_ScriptsMenu.dll, opened with F10). See ScriptsMenuApi.h.
void __cdecl MenuSave();

scriptsmenu::SScriptMenuVar g_arrMenuVars[] = {
    {"ESC in a submenu selects \"Back\"", scriptsmenu::EVarType_Bool, &g_bMenuEscInSubmenu, 0.0f, 0.0f, 0.0f, nullptr},
    {"Use another exit key instead of ESC", scriptsmenu::EVarType_Bool, &g_bMenuUseHotkey, 0.0f, 0.0f, 0.0f,
     nullptr},
    {"Exit key (dialogue and trade)", scriptsmenu::EVarType_Key, &g_iMenuKey, 0.0f, 0.0f, 0.0f, nullptr},
};
scriptsmenu::SScriptMenu g_Menu = {"EscEndDialog", &MenuSave, g_arrMenuVars,
                                   static_cast<int>(sizeof(g_arrMenuVars) / sizeof(g_arrMenuVars[0]))};

// Takes over the key chosen in the menu (engine key code -> name, checked like ExitHotkey from the ini).
void ApplyMenuKey(GEInt a_iCode)
{
    g_iAppliedKey = a_iCode; // also for refused codes: log once, not every frame
    eCInpShared::eEKeyboardStateOffset enuKey = static_cast<eCInpShared::eEKeyboardStateOffset>(a_iCode);
    bCString strName = eCApplication::GetInstance().GetKeyboard().GetKeyName(enuKey);
    escenddialog::SHotkey h = escenddialog::ParseHotkey(strName.GetText());
    if (h.eKind != escenddialog::EHotkey_Key)
    {
        Log("menu: key code %d (%s) cannot be the exit key - ESC only", a_iCode, strName.GetText());
        g_Settings.Hotkey = escenddialog::SHotkey();
        return;
    }
    g_Settings.Hotkey = h;
    g_enuHotkey = enuKey;
    g_HotkeyEdge = escenddialog::SHotkeyEdge();
    Log("menu: exit key set to %s (engine key %d)", h.strName, a_iCode);
}

// Applies the values the menu may have changed (called every frame and before saving).
void SyncMenuSettings()
{
    g_Settings.bEscInSubmenu = g_bMenuEscInSubmenu;
    if (g_bMenuUseHotkey && g_iMenuKey > 0 && g_iMenuKey != g_iAppliedKey)
        ApplyMenuKey(g_iMenuKey);
    bool const bActive =
        g_bMenuUseHotkey && (g_Settings.Hotkey.eKind == escenddialog::EHotkey_Mouse ||
                             (g_Settings.Hotkey.eKind == escenddialog::EHotkey_Key && g_iAppliedKey > 0));
    if (bActive != (g_bHotkeyActive != GEFalse))
    {
        g_bHotkeyActive = bActive ? GETrue : GEFalse;
        g_HotkeyEdge = escenddialog::SHotkeyEdge();
        if (bActive)
            Log("menu: exit key %s on - ESC only highlights", g_Settings.Hotkey.strName);
        else
            Log("menu: extra exit key off - ESC ends the dialogue");
    }
}

// "Save" button of the scripts menu: write the two settings the menu shows into Ini\EscEndDialog.ini.
void __cdecl MenuSave()
{
    SyncMenuSettings();
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\EscEndDialog.ini", MAX_PATH, strPath, nullptr))
        return;
    char const *strHotkey = g_bHotkeyActive ? g_Settings.Hotkey.strName : "ESC";
    ::WritePrivateProfileStringA("Main", "EscInSubmenu", g_bMenuEscInSubmenu ? "true" : "false", strPath);
    ::WritePrivateProfileStringA("Main", "ExitHotkey", strHotkey, strPath);
    Log("menu: saved EscInSubmenu=%s ExitHotkey=%s to Ini\\EscEndDialog.ini", g_bMenuEscInSubmenu ? "true" : "false",
        strHotkey);
}

// Registers the settings page in the scripts menu, the way ItemMap does it: make sure the menu DLL is loaded
// (script DLLs load alphabetically, Script_EscEndDialog before Script_ScriptsMenu), then call its export.
void RegisterMenu()
{
    g_bMenuEscInSubmenu = g_Settings.bEscInSubmenu;
    g_bMenuUseHotkey = g_bHotkeyActive != GEFalse;
    if (g_Settings.Hotkey.eKind == escenddialog::EHotkey_Key && g_iAppliedKey > 0)
        g_iMenuKey = g_iAppliedKey;
    else if (g_Settings.Hotkey.eKind == escenddialog::EHotkey_Mouse)
        g_iMenuKey = 0; // a mouse button cannot be shown as a key; assigning a key in the menu replaces it

    if (::GetFileAttributesA("scripts\\Script_ScriptsMenu.dll") == INVALID_FILE_ATTRIBUTES)
    {
        Log("menu: Script_ScriptsMenu.dll not installed - no page in the scripts menu (F10)");
        return;
    }
    GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll");
    HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
    scriptsmenu::FRegisterScriptMenu pRegister =
        hMenu ? reinterpret_cast<scriptsmenu::FRegisterScriptMenu>(::GetProcAddress(hMenu, "RegisterScriptMenu"))
              : nullptr;
    if (!pRegister)
    {
        Log("menu: Script_ScriptsMenu.dll has no RegisterScriptMenu - no page in the scripts menu");
        return;
    }
    pRegister(&g_Menu);
    g_bMenuRegistered = GETrue;
    Log("menu: page 'EscEndDialog' registered in the scripts menu (F10)");
}

// Engine component: hotkey polling and applying menu changes. Created once, after the ESC patch.
void StartComponent()
{
    // Creates the component through the property system, as the SDK example Script_RemoteControl does.
    static bCAccessorCreator s_Hotkey(bTClassName<mCEscEndDialogHotkey>::GetUnmangled());
}

// Settings file: Ini\EscEndDialog.ini, section [Main] (same place and layout as other script mods, so Union+
// can install it from ScriptFiles\Ini and show it in its Scripts tab). Missing file/keys -> defaults.
void ReadSettings()
{
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\EscEndDialog.ini", MAX_PATH, strPath, nullptr))
        return;
    if (::GetFileAttributesA(strPath) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", strPath);

    char strEnabled[64], strSubmenu[64], strSelfCheck[64], strHotkey[64];
    ::GetPrivateProfileStringA("Main", "Enabled", "", strEnabled, sizeof(strEnabled), strPath);
    ::GetPrivateProfileStringA("Main", "EscInSubmenu", "", strSubmenu, sizeof(strSubmenu), strPath);
    ::GetPrivateProfileStringA("Main", "SelfCheck", "", strSelfCheck, sizeof(strSelfCheck), strPath);
    ::GetPrivateProfileStringA("Main", "ExitHotkey", "", strHotkey, sizeof(strHotkey), strPath);
    g_Settings = escenddialog::ParseSettings(strEnabled, strSubmenu, strSelfCheck, strHotkey);
    Log("settings: Enabled=%d EscInSubmenu=%d SelfCheck=%d ExitHotkey=%s", static_cast<GEInt>(g_Settings.bEnabled),
        static_cast<GEInt>(g_Settings.bEscInSubmenu), static_cast<GEInt>(g_Settings.bSelfCheck),
        g_Settings.Hotkey.strName);
}

GEBool Install()
{
    ReadSettings();
    if (!g_Settings.bEnabled)
    {
        Log("install: Enabled=false in Ini\\EscEndDialog.ini - nothing patched, the game behaves as without the mod");
        return GEFalse;
    }

    g_uGameBase = reinterpret_cast<GEU32>(::GetModuleHandleA("Game.dll"));
    if (!g_uGameBase)
    {
        Log("install: Game.dll not loaded");
        return GEFalse;
    }

    // Find the game code by RTTI names, code patterns and import/export names (no fixed addresses).
    escenddialog::locate::SImage const img = escenddialog::locate::ImageOfModule(reinterpret_cast<HMODULE>(g_uGameBase));
    if (!img.uSize || !LocateSafe(img, &g_Loc))
    {
        Log("install: %s (different Game.dll, or another mod changed this code) - mod disabled",
            img.uSize ? g_Loc.strError : "Game.dll headers not readable");
        return GEFalse;
    }
    Log("locate: gCHUDViewDialog2 vtable Game+%X slot +%X -> ESC handler Game+%X (find exit Game+%X, list at "
        "this+%X)",
        g_Loc.uVtblView, g_Loc.uSlotSelectExit, g_Loc.uSelectExit, g_Loc.uFindExit, g_Loc.uListOffset);
    Log("locate: gCHUDListCtrlDialog vtable Game+%X slot +%X -> click path Game+%X -> ExecuteDialogInfo Game+%X",
        g_Loc.uVtblList, g_Loc.uSlotActivate, g_Loc.uActivate, g_Loc.uExecuteDialogInfo);
    if (escenddialog::locate::SameLayout(g_Loc, escenddialog::locate::KnownCp17514()))
        Log("locate: same layout as Game.dll CP 1.75.14 (15.01.2022), the version the mod was tested with");
    else
        Log("locate: layout differs from CP 1.75.14 - addresses were found by search; please report whether ESC "
            "works with this Game.dll");

    GEU32 *pSlot = reinterpret_cast<GEU32 *>(g_uGameBase + g_Loc.uVtblView + g_Loc.uSlotSelectExit);

    g_pGetSelectionMark = reinterpret_cast<FGetSelectionMark>(
        GetProcAddress("GFC.dll", "?GetSelectionMark@CFFGFCListCtrl@@QBEHXZ"));
    g_pGetItemData =
        reinterpret_cast<FGetItemData>(GetProcAddress("GFC.dll", "?GetItemData@CFFGFCListCtrl@@QBEPAXH@Z"));
    if (!g_pGetSelectionMark || !g_pGetItemData)
    {
        Log("install: GFC.dll exports not found - mod disabled");
        return GEFalse;
    }
    g_pActivate = reinterpret_cast<FActivate>(g_uGameBase + g_Loc.uActivate);
    g_pOriginalSelectExit = reinterpret_cast<FSelectExit>(*pSlot);

    DWORD uOldProtect = 0;
    if (!::VirtualProtect(pSlot, sizeof(*pSlot), PAGE_READWRITE, &uOldProtect))
    {
        Log("install: VirtualProtect failed - mod disabled");
        return GEFalse;
    }
    *pSlot = reinterpret_cast<GEU32>(&SelectExit);
    ::VirtualProtect(pSlot, sizeof(*pSlot), uOldProtect, &uOldProtect);
    ::FlushInstructionCache(::GetCurrentProcess(), pSlot, sizeof(*pSlot));

    Log("install: ok (Game.dll at %08X)", g_uGameBase);
    InstallHotkey();
    StartComponent();
    RegisterMenu();
    return GETrue;
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("EscEndDialog.log", "w");
    Log("Script_EscEndDialog " EED_VERSION_STRING);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    else if (dwReason == DLL_PROCESS_DETACH && g_bMenuRegistered)
    {
        // as TimeMultiplier does: remove the page if the menu DLL is still loaded
        HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
        scriptsmenu::FUnregisterScriptMenu pUnregister =
            hMenu ? reinterpret_cast<scriptsmenu::FUnregisterScriptMenu>(::GetProcAddress(hMenu, "UnregisterScriptMenu"))
                  : nullptr;
        if (pUnregister)
            pUnregister(g_Menu.pName);
    }
    return TRUE;
}

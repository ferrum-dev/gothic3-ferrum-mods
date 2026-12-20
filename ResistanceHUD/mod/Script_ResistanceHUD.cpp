// Script_ResistanceHUD.dll - shows the focused NPC's damage vulnerabilities under its health bar,
// e.g. "Огонь ×1.5  Лёд: иммун  Дроб. ×0.5".
//
// The numbers are NOT a copy: the mod calls the lookup function of Script_NewBalance.dll (Union+ TotalRebalance),
// the same one its AssessHit uses, so the line always shows what the damage formula really applies
// (see ResistanceHudLogic.h). The function is found by a byte signature; no match -> the mod stays passive.
//
// Drawing works like Script_StatBarValues.dll: hook of the exported CFFGFCWnd::OnPaint (GFC.dll); when the HUD
// window 0x5035 paints, the focus health bar 0x4FA2 (sibling of it) is located and the text is drawn on the
// desktop device context below it. Everything that runs while painting is inside __try/__except: an exception
// here must never reach Script_ItemMap's OnPaint guard (it switches the U map off for the session).
// After 3 exceptions the mod switches itself off until the game is restarted (logged).
//
// Settings: Ini\ResistanceHUD.ini [Main]. Log: ResistanceHUD.log in the game folder.
// Page "ResistanceHUD" in the scripts menu (F10) if Script_ScriptsMenu.dll is installed.

#include <g3sdk/Engine.h>
#include <g3sdk/GFC.h>
#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "ResistanceHudLogic.h"
#include "ResistanceHudMenu.h"
#include "Version.h"

namespace
{

GEU32 const HUD_WINDOW_ID = 0x5035;  // window whose OnPaint StatBarValues uses as "HUD is being drawn"
GEU32 const FOCUS_BAR_ID = 0x4FA2;   // health bar of the focused NPC (sibling of HUD_WINDOW_ID)
int const MAX_EXCEPTIONS = 3;

FILE *g_pLog = nullptr;

reshud::SSettings g_Settings;
GEBool g_bActive = GEFalse; // hook installed and lookup found

// F10 page
void __cdecl MenuSave();
reshud::SMenuValues g_MenuValues = {};
scriptsmenu::SScriptMenuVar g_arrMenuVars[reshud::EMenuVarCount] = {};
scriptsmenu::SScriptMenu g_Menu = {"ResistanceHUD", &MenuSave, g_arrMenuVars, reshud::EMenuVarCount};
GEBool g_bMenuRegistered = GEFalse;

// NewBalance lookup: fastcall, ecx = Entity const *, edx = gEDamageType, returns the level (see logic header).
using FLookup = int(__fastcall *)(Entity const *, int);
FLookup g_pLookup = nullptr;
// 1.2.0: "New Balance and Combat" (Union+ Y_01) has no table: the classes come from the species/class/name of the
// victim (reshud::Y01Level), the numbers are the build's fixed ones.
bool g_bY01 = false;

// Font (created on first use and again when size/bold/name change from the menu).
GEU32 g_uFont = 0;
int g_iFontMadeSize = 0;
bool g_bFontMadeBold = false;
char g_strFontMadeName[64] = "";

// Cache of the last focused NPC (the lookup walks a 131-entry map with string compares, not every frame).
eCEntity *g_pCachedEntity = nullptr;
DWORD g_uCachedAt = 0;
int g_arrCachedLevels[reshud::EColumn_Count] = {};

int g_iExceptions = 0;

reshud::SShowKeyState g_ShowKey;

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

// --- NewBalance lookup ------------------------------------------------------------------------------------------

// 1.2.0: the Y_01 "New Balance and Combat" build. Needs UseNewDamageCalculation=false (with true the class scales
// the victim's armor instead of the damage and there is nothing to show).
GEBool FindY01(unsigned char const *a_pBase, IMAGE_NT_HEADERS const *a_pNt)
{
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(a_pNt);
    size_t uTotal = 0;
    unsigned char const *pHit = nullptr;
    for (WORD i = 0; i < a_pNt->FileHeader.NumberOfSections; i++, pSec++)
    {
        if (!(pSec->Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        size_t arrHits[4];
        size_t uFound = reshud::FindY01Signature(a_pBase + pSec->VirtualAddress, pSec->Misc.VirtualSize, arrHits, 4);
        if (uFound >= 1 && !pHit)
            pHit = a_pBase + pSec->VirtualAddress + arrHits[0];
        uTotal += uFound;
    }
    if (uTotal != 1)
    {
        Log("lookup: neither the TotalRebalance table nor the New Balance and Combat function was found in "
            "Script_NewBalance.dll (%u hits) - other NewBalance version? Mod disabled.",
            static_cast<unsigned>(uTotal));
        return GEFalse;
    }
    char strIni[MAX_PATH] = "";
    ::GetModuleFileNameA(nullptr, strIni, MAX_PATH);
    char *pSlash = std::strrchr(strIni, '\\');
    if (pSlash)
        *pSlash = 0;
    std::strncat(strIni, "\\Ini\\newbalance.ini", MAX_PATH - std::strlen(strIni) - 1);
    char strValue[32] = "";
    ::GetPrivateProfileStringA("Script", "UseNewDamageCalculation", "false", strValue, sizeof(strValue), strIni);
    if (strValue[0] == 't' || strValue[0] == 'T' || strValue[0] == '1')
    {
        Log("lookup: New Balance and Combat found, but UseNewDamageCalculation=true in Ini\\newbalance.ini: the "
            "vulnerabilities then change the victim's armor, not the damage. Mod disabled.");
        return GEFalse;
    }
    g_bY01 = true;
    Log("lookup: New Balance and Combat (21.03.2026) - no table, vulnerabilities by species/class/name (function at "
        "Script_NewBalance.dll+0x%X); Weak x1.6, Strong x0.5, SlightlyWeak x1.2, SlightlyStrong x0.8",
        static_cast<unsigned>(pHit - a_pBase));
    return GETrue;
}

GEBool FindLookup()
{
    HMODULE hNB = ::GetModuleHandleA("Script_NewBalance.dll");
    if (!hNB)
    {
        Log("lookup: Script_NewBalance.dll is not loaded - nothing to show (this mod reads NewBalance's table)");
        return GEFalse;
    }
    auto pBase = reinterpret_cast<unsigned char const *>(hNB);
    auto pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(pBase);
    auto pNt = reinterpret_cast<IMAGE_NT_HEADERS const *>(pBase + pDos->e_lfanew);
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(pNt);
    size_t uTotal = 0;
    unsigned char const *pHit = nullptr;
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++, pSec++)
    {
        if (!(pSec->Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        size_t arrHits[4];
        size_t uFound = reshud::FindSignature(pBase + pSec->VirtualAddress, pSec->Misc.VirtualSize, arrHits, 4);
        if (uFound >= 1 && !pHit)
            pHit = pBase + pSec->VirtualAddress + arrHits[0];
        uTotal += uFound;
    }
    if (uTotal == 0)
        return FindY01(pBase, pNt);
    if (uTotal != 1)
    {
        Log("lookup: signature found %u times in Script_NewBalance.dll (need exactly 1) - other NewBalance version? "
            "Mod disabled.",
            static_cast<unsigned>(uTotal));
        return GEFalse;
    }
    g_pLookup = reinterpret_cast<FLookup>(const_cast<unsigned char *>(pHit));
    Log("lookup: found at Script_NewBalance.dll+0x%X", static_cast<unsigned>(pHit - pBase));
    return GETrue;
}

char const *RoleOf(Entity const &a_Entity)
{
    eCEntity *pEntity = a_Entity.GetInstance();
    if (!pEntity)
        return "";
    gCNPC_PS *pNpc = static_cast<gCNPC_PS *>(pEntity->GetPropertySet(eEPropertySetType_NPC));
    if (!pNpc)
        return "";
    GELPCChar p = pNpc->RoleDescription.GetText();
    return p ? p : "";
}

// 1.2.0: species, class, name and status of the focused NPC for reshud::Y01Level (gCNPC_PS::Species / Class are enum
// containers: vtable + value, the value is at +4; StatusEffects is a plain 32-bit value).
reshud::SY01Victim ReadY01Victim(Entity const &a_Entity)
{
    reshud::SY01Victim Victim;
    eCEntity *pEntity = a_Entity.GetInstance();
    if (!pEntity)
        return Victim;
    gCNPC_PS *pNpc = static_cast<gCNPC_PS *>(pEntity->GetPropertySet(eEPropertySetType_NPC));
    if (!pNpc)
        return Victim;
    auto pBytes = reinterpret_cast<unsigned char const *>(pNpc);
    Victim.iSpecies = *reinterpret_cast<int const *>(pBytes + 0x30 + 4);
    Victim.iClass = *reinterpret_cast<int const *>(pBytes + 0x40 + 4);
    Victim.bFrozen = (*reinterpret_cast<GEU32 const *>(pBytes + 0x188) & reshud::EStatus_Frozen) != 0;
    GELPCChar strName = a_Entity.GetName().GetText();
    if (strName)
    {
        Victim.bNameIce = std::strstr(strName, "Ice") != nullptr;
        Victim.bNameStone = std::strstr(strName, "Stone") != nullptr;
    }
    return Victim;
}

// Levels of the focused NPC, cached for one second per entity.
void GetLevels(Entity const &a_Focus, int (&a_arrLevels)[reshud::EColumn_Count])
{
    eCEntity *pEntity = a_Focus.GetInstance();
    DWORD uNow = ::GetTickCount();
    if (pEntity == g_pCachedEntity && uNow - g_uCachedAt < 1000)
    {
        std::memcpy(a_arrLevels, g_arrCachedLevels, sizeof(g_arrCachedLevels));
        return;
    }
    GEBool bNew = pEntity != g_pCachedEntity;
    if (g_bY01)
    {
        reshud::SY01Victim Victim = ReadY01Victim(a_Focus);
        for (int i = 0; i < reshud::EColumn_Count; i++)
            g_arrCachedLevels[i] = reshud::Y01DisplayCode(reshud::Y01Level(Victim, reshud::DamageTypeOfColumn(i)));
    }
    else
    {
        for (int i = 0; i < reshud::EColumn_Count; i++)
            g_arrCachedLevels[i] = g_pLookup(&a_Focus, reshud::DamageTypeOfColumn(i));
    }
    g_pCachedEntity = pEntity;
    g_uCachedAt = uNow;
    std::memcpy(a_arrLevels, g_arrCachedLevels, sizeof(g_arrCachedLevels));
    if (bNew)
    {
        static int s_iLogged = 0;
        if (s_iLogged < 200) // enough to check in-game targets, without growing the log forever
        {
            s_iLogged++;
            if (g_bY01)
                Log("focus: '%s' species %d class %d -> codes %d %d %d %d %d %d", a_Focus.GetName().GetText(),
                    ReadY01Victim(a_Focus).iSpecies, ReadY01Victim(a_Focus).iClass, a_arrLevels[0], a_arrLevels[1],
                    a_arrLevels[2], a_arrLevels[3], a_arrLevels[4], a_arrLevels[5]);
            else
            Log("focus: '%s' role '%s' -> levels %d %d %d %d %d %d", a_Focus.GetName().GetText(), RoleOf(a_Focus),
                a_arrLevels[0], a_arrLevels[1], a_arrLevels[2], a_arrLevels[3], a_arrLevels[4], a_arrLevels[5]);
        }
    }
}

// --- drawing ----------------------------------------------------------------------------------------------------

GEU32 EnsureFont()
{
    if (g_uFont && g_iFontMadeSize == g_Settings.iFontSize && g_bFontMadeBold == g_Settings.bFontBold &&
        std::strcmp(g_strFontMadeName, g_Settings.strFontName) == 0)
        return g_uFont;
    SFFGUIFont Font;
    Font.FaceName = g_Settings.strFontName;
    Font.Height = g_Settings.iFontSize;
    Font.Width = 0;
    Font.Weight = g_Settings.bFontBold ? FW_BOLD : FW_NORMAL;
    Font.CharSet = RUSSIAN_CHARSET; // Cyrillic glyphs
    Font.OutPrecision = 0;
    Font.Quality = 0;
    Font.PitchAndFamily = 0;
    Font.Italic = 0;
    GEU32 uFont = eCGUIModule::GetInstance().GetAdmin().CreateFontA(Font);
    Log("font: '%s' %d%s -> handle %u", g_Settings.strFontName, g_Settings.iFontSize,
        g_Settings.bFontBold ? " bold" : "", uFont);
    g_uFont = uFont;
    g_iFontMadeSize = g_Settings.iFontSize;
    g_bFontMadeBold = g_Settings.bFontBold;
    lstrcpynA(g_strFontMadeName, g_Settings.strFontName, sizeof(g_strFontMadeName));
    return g_uFont;
}

bCFloatAlphaColor ColorOf(reshud::EKind a_eKind)
{
    switch (a_eKind)
    {
    case reshud::EKind_Weak: return bCFloatAlphaColor(0.45f, 1.0f, 0.45f, 1.0f);   // more damage: green
    case reshud::EKind_Resist: return bCFloatAlphaColor(1.0f, 0.75f, 0.3f, 1.0f);  // less damage: orange
    case reshud::EKind_Immune: return bCFloatAlphaColor(1.0f, 0.35f, 0.35f, 1.0f); // no damage: red
    default: return bCFloatAlphaColor(0.85f, 0.85f, 0.85f, 1.0f);
    }
}

// Diagnostics: why Draw() returned without drawing. Each reason is logged its first 3 times and every 2000th.
enum EExit
{
    EExit_Disabled,
    EExit_NoKeyboard, // 1.1.1: the game is closing - the engine keyboard is gone
    EExit_KeyNotPressed,
    EExit_Paused,
    EExit_GuiOpen,
    EExit_Dialog,
    EExit_NoParent,
    EExit_NoBar,
    EExit_BarHidden, // only logged, drawing goes on
    EExit_NoPlayer,
    EExit_NoFocus,
    EExit_FocusNotNpc,
    EExit_FocusDead,
    EExit_AllNormal,
    EExit_NoDC,
    EExit_NoFont,
    EExit_Drawn,
    EExit_Count
};
char const *const g_arrExitNames[EExit_Count] = {
    "disabled", "game closing (no keyboard)", "show key not pressed / toggled off", "game paused", "menu/page open", "dialog running", "no parent window", "no focus bar 0x4FA2",
    "focus bar not visible", "no player", "no focus entity", "focus is not an NPC", "focus is dead",
    "all damage types x1", "no device context", "no font", "drawn"};
unsigned g_arrExitCount[EExit_Count] = {};

void Note(EExit a_eExit)
{
    unsigned uCount = ++g_arrExitCount[a_eExit];
    if (uCount <= 3 || uCount % 2000 == 0)
        Log("draw: %s (#%u)", g_arrExitNames[a_eExit], uCount);
}

GEBool IsHudQuiet()
{
    gCSession &Session = gCSession::GetInstance();
    if (Session.IsPaused())
        return Note(EExit_Paused), GETrue;
    gCGUIManager *pGui = Session.GetGUIManager();
    if (!pGui || pGui->IsMenuOpen() || pGui->IsAnyPageOpen())
        return Note(EExit_GuiOpen), GETrue;
    gCInfoManager_PS *pInfo = gCInfoManager_PS::GetInstance();
    if (pInfo && static_cast<GEBool>(pInfo->IsRunning))
        return Note(EExit_Dialog), GETrue;
    return GEFalse;
}

// 1.1.1: eCApplication::GetKeyboard returns the pointer at [app+594h] as a reference; it is null while the game
// closes, and windows are still painted then (17.12.2026: 5 AV read 00000200 in eCKeyboard::KeyPressed on exit).
// The volatile copy keeps the compiler from dropping the null check of a reference.
eCKeyboard *AppKeyboard()
{
    eCKeyboard *volatile pKeyboard = &eCApplication::GetInstance().GetKeyboard();
    return pKeyboard;
}

GEBool g_bShowKeyPending = GEFalse; // 1.1.2: no engine keyboard at ResolveShowKey - resolve again in Draw
void ResolveShowKey();

void Draw(CFFGFCWnd *a_pHudWnd)
{
    reshud::SyncMenu(g_MenuValues, g_Settings);
    if (!g_Settings.bEnabled)
        return Note(EExit_Disabled);
    eCKeyboard *pKeyboard = AppKeyboard();
    if (!pKeyboard)
        return Note(EExit_NoKeyboard); // closing: session, GUI and entities may be gone too
    if (g_bShowKeyPending)
        ResolveShowKey();
    // Polled every HUD frame (also while a menu is open) so the toggle sees each press exactly once.
    GEBool bKeyDown = GEFalse;
    if (g_Settings.iShowMode != reshud::EShowMode_Always && g_Settings.iShowKeyCode > 0)
        bKeyDown = pKeyboard->KeyPressed(
            static_cast<eCInpShared::eEKeyboardStateOffset>(g_Settings.iShowKeyCode));
    if (!g_ShowKey.Update(g_Settings.iShowMode, bKeyDown != GEFalse))
        return Note(EExit_KeyNotPressed);
    if (IsHudQuiet())
        return;

    CFFGFCWnd *pParent = a_pHudWnd->GetParentWindow();
    if (!pParent)
        return Note(EExit_NoParent);
    CFFGFCWnd *pBar = pParent->GetDlgItem(FOCUS_BAR_ID);
    if (!pBar)
        return Note(EExit_NoBar);

    Entity Player = Entity::GetPlayer();
    if (Player == None)
        return Note(EExit_NoPlayer);
    Entity Focus = Player.Focus.GetFocusEntity();
    if (Focus == None)
        return Note(EExit_NoFocus);
    if (!Focus.IsNPC())
        return Note(EExit_FocusNotNpc);
    if (Focus.IsDead())
        return Note(EExit_FocusDead);
    if (!pBar->IsWindowVisible())
        Note(EExit_BarHidden); // StatBarValues does not check this either: draw anyway

    int arrLevels[reshud::EColumn_Count];
    GetLevels(Focus, arrLevels);

    reshud::SSegment arrSegments[reshud::EColumn_Count];
    int iCount = reshud::BuildSegments(arrLevels, g_Settings.bShowNormal, g_Settings.iLanguage, arrSegments);
    if (iCount == 0)
        return Note(EExit_AllNormal);

    CFFGFCWnd *pDesktop = a_pHudWnd->GetDesktopWindow();
    CFFGFCDeviceContext *pDC = pDesktop ? pDesktop->GetDC() : nullptr;
    if (!pDC)
        return Note(EExit_NoDC);
    GEU32 uFont = EnsureFont();
    if (!uFont)
        return Note(EExit_NoFont);

    // measure
    int arrWidth[reshud::EColumn_Count];
    int iHeight = 0;
    int iTotal = 0;
    for (int i = 0; i < iCount; i++)
    {
        bCRect Rect;
        pDC->CalcTextRect(uFont, arrSegments[i].strText.c_str(), -1, Rect, 0);
        arrWidth[i] = Rect.GetWidth();
        if (Rect.GetHeight() > iHeight)
            iHeight = Rect.GetHeight();
        iTotal += arrWidth[i];
    }
    int iGap = iHeight > 0 ? iHeight : 12;
    iTotal += iGap * (iCount - 1);

    bCRect BarRect;
    pBar->GetWindowRect(BarRect);
    int iX = (BarRect.GetLeft() + BarRect.GetRight()) / 2 - iTotal / 2;
    int iY = BarRect.GetBottom() + g_Settings.iOffsetY;

    bCFloatAlphaColor Shadow(0.0f, 0.0f, 0.0f, 0.85f);
    for (int i = 0; i < iCount; i++)
    {
        wchar_t const *strText = arrSegments[i].strText.c_str();
        bCRect ShadowRect(iX + 1, iY + 1, iX + 1 + arrWidth[i], iY + 1 + iHeight);
        pDC->DrawTextA(uFont, strText, -1, &ShadowRect, 0, Shadow, nullptr);
        bCRect TextRect(iX, iY, iX + arrWidth[i], iY + iHeight);
        pDC->DrawTextA(uFont, strText, -1, &TextRect, 0, ColorOf(arrSegments[i].eKind), nullptr);
        iX += arrWidth[i] + iGap;
    }
    Note(EExit_Drawn);
}

// No C++ objects in here: __try needs a frame without unwinding.
void DrawGuarded(CFFGFCWnd *a_pHudWnd)
{
    __try
    {
        Draw(a_pHudWnd);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_iExceptions++;
        g_pCachedEntity = nullptr;
        Log("paint: exception 0x%08X (%d of %d)", GetExceptionCode(), g_iExceptions, MAX_EXCEPTIONS);
        if (g_iExceptions >= MAX_EXCEPTIONS)
        {
            g_bActive = GEFalse;
            Log("paint: too many exceptions - display switched off until the game is restarted");
        }
    }
}

GEU32 HudWindowId(CFFGFCWnd *a_pWnd)
{
    __try
    {
        return a_pWnd ? a_pWnd->GetDlgCtrlID() : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

mCFunctionHook Hook_OnPaint;
unsigned g_uPaintCalls = 0;
unsigned g_uHudPaints = 0;

void GE_STDCALL OnPaint(CFFGFCWnd *a_pThis)
{
    Hook_OnPaint.GetOriginalFunction(&OnPaint)(a_pThis);
    if (!g_bActive)
        return;
    g_uPaintCalls++;
    GEBool bHud = HudWindowId(a_pThis) == HUD_WINDOW_ID;
    if (bHud)
        g_uHudPaints++;
    if (g_uPaintCalls == 1 || g_uPaintCalls == 1000 || g_uPaintCalls % 50000 == 0 || (bHud && g_uHudPaints == 1))
        Log("paint: %u OnPaint calls, %u of them HUD window 0x%X", g_uPaintCalls, g_uHudPaints, HUD_WINDOW_ID);
    if (bHud)
        DrawGuarded(a_pThis);
}

// --- settings and F10 menu --------------------------------------------------------------------------------------

void GetIniPath(char (&a_strPath)[MAX_PATH])
{
    if (!::GetFullPathNameA("Ini\\ResistanceHUD.ini", MAX_PATH, a_strPath, nullptr))
        a_strPath[0] = 0;
}

void ReadSettings()
{
    char strPath[MAX_PATH];
    GetIniPath(strPath);
    if (!strPath[0])
        return;
    if (::GetFileAttributesA(strPath) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", strPath);
    char strValue[64];
    reshud::SSettings &s = g_Settings;
    ::GetPrivateProfileStringA("Main", "Enabled", "true", strValue, sizeof(strValue), strPath);
    s.bEnabled = reshud::ParseBool(strValue, true);
    ::GetPrivateProfileStringA("Main", "ShowMode", "always", strValue, sizeof(strValue), strPath);
    s.iShowMode = reshud::ParseShowMode(strValue);
    ::GetPrivateProfileStringA("Main", "ShowKey", "LEFT ALT", strValue, sizeof(strValue), strPath);
    reshud::NormalizeKeyName(strValue, "LEFT ALT", s.strShowKey);
    ::GetPrivateProfileStringA("Main", "ShowNormal", "false", strValue, sizeof(strValue), strPath);
    s.bShowNormal = reshud::ParseBool(strValue, false);
    ::GetPrivateProfileStringA("Main", "Language", "ru", strValue, sizeof(strValue), strPath);
    s.iLanguage = reshud::ParseLanguage(strValue);
    ::GetPrivateProfileStringA("Main", "FontName", "Arial", s.strFontName, sizeof(s.strFontName), strPath);
    if (!s.strFontName[0])
        lstrcpynA(s.strFontName, "Arial", sizeof(s.strFontName));
    ::GetPrivateProfileStringA("Main", "FontSize", "16", strValue, sizeof(strValue), strPath);
    s.iFontSize = reshud::ClampFontSize(reshud::ParseInt(strValue, 16));
    ::GetPrivateProfileStringA("Main", "FontBold", "true", strValue, sizeof(strValue), strPath);
    s.bFontBold = reshud::ParseBool(strValue, true);
    ::GetPrivateProfileStringA("Main", "OffsetY", "4", strValue, sizeof(strValue), strPath);
    s.iOffsetY = reshud::ClampOffsetY(reshud::ParseInt(strValue, 4));
    Log("settings: ShowMode=%s ShowKey=%s", reshud::ShowModeName(s.iShowMode), s.strShowKey);
    Log("settings: Enabled=%d ShowNormal=%d Language=%s Font='%s' %d%s OffsetY=%d", s.bEnabled, s.bShowNormal,
        reshud::LanguageName(s.iLanguage), s.strFontName, s.iFontSize, s.bFontBold ? " bold" : "", s.iOffsetY);
}

// Engine name of a key code ("LEFT ALT"); empty if the engine does not know it.
void KeyNameOf(int a_iCode, char (&a_strOut)[32])
{
    a_strOut[0] = 0;
    if (a_iCode <= 0)
        return;
    auto enuKey = static_cast<eCInpShared::eEKeyboardStateOffset>(a_iCode); // GetKeyName takes a reference
    eCKeyboard *pKeyboard = AppKeyboard();
    if (!pKeyboard)
        return;
    bCString strName = pKeyboard->GetKeyName(enuKey);
    GELPCChar p = strName.GetText();
    lstrcpynA(a_strOut, p ? p : "", sizeof(a_strOut));
}

// ShowKey from the ini -> engine key code. Unknown name -> LEFT ALT (logged).
void ResolveShowKey()
{
    eCKeyboard *pKeyboard = AppKeyboard();
    // 1.1.2: without the keyboard every name resolves to 0; that is not a wrong ShowKey in the ini, so keep the name
    // and resolve it again from Draw instead of falling back to LEFT ALT.
    if (!pKeyboard)
    {
        if (!g_bShowKeyPending)
            Log("key: engine keyboard not available yet - ShowKey is resolved on a later frame");
        g_bShowKeyPending = GETrue;
        return;
    }
    g_bShowKeyPending = GEFalse;
    int iCode = static_cast<int>(pKeyboard->GetKeyByName(bCString(g_Settings.strShowKey)));
    char strBack[32];
    KeyNameOf(iCode, strBack);
    if (iCode <= 0 || lstrcmpiA(strBack, g_Settings.strShowKey) != 0)
    {
        Log("key: ShowKey='%s' is not an engine key name (got %d '%s') - using LEFT ALT", g_Settings.strShowKey, iCode,
            strBack);
        lstrcpynA(g_Settings.strShowKey, "LEFT ALT", sizeof(g_Settings.strShowKey));
        iCode = static_cast<int>(pKeyboard->GetKeyByName(bCString("LEFT ALT")));
    }
    g_Settings.iShowKeyCode = iCode;
    Log("key: ShowKey=%s (code %d), ShowMode=%s", g_Settings.strShowKey, iCode,
        reshud::ShowModeName(g_Settings.iShowMode));
}

void __cdecl MenuSave()
{
    reshud::SyncMenu(g_MenuValues, g_Settings);
    char strKey[32];
    KeyNameOf(g_Settings.iShowKeyCode, strKey);
    if (strKey[0])
        lstrcpynA(g_Settings.strShowKey, strKey, sizeof(g_Settings.strShowKey));
    char strPath[MAX_PATH];
    GetIniPath(strPath);
    if (strPath[0] && reshud::WriteMenuSettingsToIni(strPath, g_Settings, strKey))
        Log("menu: saved to Ini\\ResistanceHUD.ini");
    else
        Log("menu: saving FAILED (error %lu) - values stay active until the game is closed", ::GetLastError());
}

void RegisterMenu()
{
    g_MenuValues = reshud::MenuValuesFrom(g_Settings);
    reshud::FillMenuVars(g_MenuValues, g_arrMenuVars);
    if (::GetFileAttributesA("scripts\\Script_ScriptsMenu.dll") == INVALID_FILE_ATTRIBUTES)
    {
        Log("menu: Script_ScriptsMenu.dll not installed - no page in the scripts menu (F10)");
        return;
    }
    GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll");
    HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
    auto pRegister =
        hMenu ? reinterpret_cast<scriptsmenu::FRegisterScriptMenu>(::GetProcAddress(hMenu, "RegisterScriptMenu"))
              : nullptr;
    if (!pRegister)
    {
        Log("menu: Script_ScriptsMenu.dll has no RegisterScriptMenu - no page in the scripts menu");
        return;
    }
    pRegister(&g_Menu);
    g_bMenuRegistered = GETrue;
    Log("menu: page 'ResistanceHUD' registered in the scripts menu (F10)");
}

// --- install ----------------------------------------------------------------------------------------------------

void Install()
{
    ReadSettings();
    ResolveShowKey();
    if (!FindLookup())
        return;
    HMODULE hGfc = ::GetModuleHandleA("GFC.dll");
    GELPVoid pTarget = hGfc ? reinterpret_cast<GELPVoid>(::GetProcAddress(hGfc, "?OnPaint@CFFGFCWnd@@UAEXXZ")) : nullptr;
    if (!pTarget)
    {
        Log("install: GFC.dll export CFFGFCWnd::OnPaint not found - mod disabled");
        return;
    }
    if (!Hook_OnPaint.Prepare(pTarget, &OnPaint).ThisCall().Hook())
    {
        Log("install: hook CFFGFCWnd::OnPaint FAILED - mod disabled");
        return;
    }
    g_bActive = GETrue;
    Log("install: ok%s", g_Settings.bEnabled ? "" : " (Enabled=false: passive until switched on in F10)");
    RegisterMenu();
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("ResistanceHUD.log", "w");
    Log("Script_ResistanceHUD " RH_VERSION_STRING);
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
        HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
        auto pUnregister =
            hMenu ? reinterpret_cast<scriptsmenu::FUnregisterScriptMenu>(::GetProcAddress(hMenu, "UnregisterScriptMenu"))
                  : nullptr;
        if (pUnregister)
            pUnregister(g_Menu.pName);
    }
    return TRUE;
}

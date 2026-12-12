// Script_AutoSteal.dll - QuickLoot's autoloot also robs sleeping NPCs, exactly like QuickLoot's manual steal.
//
// How QuickLoot does it (Script_QuickLoot.dll, reverse-engineered):
//   Manual quickloot of the NPC under the cursor robs it when
//     - the NPC is an NPC, not dead, not down, and its routine task is ZS_Sleep or ZS_MagicSleep (no case),
//     - QuickLootSteal=true, the hero is not in combat (QuickLoot's own flag),
//     - the hero has Perk_MasterThief (PSInventory::IsSkillActive) and sneaks (AniState == Sneak):
//   then
//       if (!Inventory.IsGeneratedPlunder()) Inventory.GeneratePlunderInvFromTreasureSets();
//       Inventory.TransferAllTo(Hero);
//   Autoloot (hotkey O) is QuickLoot's function "autoloot" (no name; found by its code). QuickLoot calls it only
//   when autoloot is switched on and all its other conditions hold (game not paused, no menu/console, hero not
//   jumping/swimming/interacting, AllowInCombat / AllowWithItemInHands / AllowWhenTransformed). It takes items
//   and corpses within 7.5 m in free line of sight, but never robs sleepers.
//
// What this mod does:
//   It hooks that autoloot function. Every time QuickLoot's autoloot runs, the mod then runs QuickLoot's manual
//   steal above on every sleeping NPC within the autoloot range (7.5 m, free line of sight). Same conditions,
//   same two calls, so the same items as QuickLoot's manual steal (worn and held items included).
//   If QuickLoot's code is not what this mod knows, the mod does nothing.
//
// It also keeps Script_TimeMultiplier's speed-up on after dialogues (see "keeping TimeMultiplier on").
//
// Settings: Ini\AutoSteal.ini [Main] Enabled, KeepTimeMultiplier, Debug; page "AutoSteal" in the scripts menu (F10)
// if Script_ScriptsMenu.dll is installed. Log: AutoSteal.log in the game folder.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ScriptsMenuApi.h"
#include "Version.h"

namespace
{

GEFloat const AUTOLOOT_RANGE = 750.0f; // cm, QuickLoot's autoloot range (constant in Script_QuickLoot.dll)
DWORD const MIN_INTERVAL = 200;        // ms between two robbing passes

FILE *g_pLog = nullptr;

struct Settings
{
    GEBool bEnabled = GETrue;
    GEBool bDebug = GEFalse; // log the full inventory of the nearest NPC whenever it changes; F11 = teleport
    GEBool bKeepTimeMultiplier = GETrue;
} g_Settings;

// Inside Script_QuickLoot.dll, found by FindQuickLoot.
GEU8 const *g_pQuickLootSteal = nullptr;  // setting QuickLootSteal
GEU8 const *g_pQuickLootCombat = nullptr; // hero is in combat
GEU8 const *g_pQuickLootToggle = nullptr; // autoloot on/off (hotkey O); only for the log
GELPVoid g_pAutoLoot = nullptr;           // QuickLoot's autoloot function
GEBool g_bQuickLootSearched = GEFalse;
GEBool g_bHooked = GEFalse;
DWORD g_dwLastRob = 0; // GetTickCount of the last robbing that took something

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

GEBool ReadBool(char const *a_strPath, char const *a_strKey, GEBool a_bDefault)
{
    char strValue[32];
    ::GetPrivateProfileStringA("Main", a_strKey, a_bDefault ? "true" : "false", strValue, sizeof(strValue),
                               a_strPath);
    return _stricmp(strValue, "true") == 0 || std::strcmp(strValue, "1") == 0;
}

void LoadSettings()
{
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\AutoSteal.ini", MAX_PATH, strPath, nullptr))
        return;
    g_Settings.bEnabled = ReadBool(strPath, "Enabled", GETrue);
    g_Settings.bDebug = ReadBool(strPath, "Debug", GEFalse);
    g_Settings.bKeepTimeMultiplier = ReadBool(strPath, "KeepTimeMultiplier", GETrue);
    Log("settings: Enabled=%d Debug=%d KeepTimeMultiplier=%d", g_Settings.bEnabled, g_Settings.bDebug,
        g_Settings.bKeepTimeMultiplier);
}

// ---- page in the scripts menu (F10), if Script_ScriptsMenu.dll is installed ---------------------------------
// The menu edits these values directly (bool = 1 byte); "Save" writes them to Ini\AutoSteal.ini.

void __cdecl MenuSave();
bool g_bMenuEnabled = true;
bool g_bMenuKeepTimeMultiplier = true;
scriptsmenu::SScriptMenuVar g_arrMenuVars[] = {
    {"Enabled (autoloot robs sleeping NPCs)", scriptsmenu::EVarType_Bool, &g_bMenuEnabled, 0.0f, 0.0f, 0.0f, nullptr},
    {"Keep TimeMultiplier on after dialogues", scriptsmenu::EVarType_Bool, &g_bMenuKeepTimeMultiplier, 0.0f, 0.0f,
     0.0f, nullptr},
};
scriptsmenu::SScriptMenu g_Menu = {"AutoSteal", &MenuSave, g_arrMenuVars,
                                   static_cast<int>(sizeof(g_arrMenuVars) / sizeof(g_arrMenuVars[0]))};
GEBool g_bMenuRegistered = GEFalse;

// Takes over what the menu changed (called every frame and by "Save"). Silent while nothing changed.
void SyncMenuSettings()
{
    if (!g_bMenuRegistered)
        return;
    GEBool bEnabled = g_bMenuEnabled ? GETrue : GEFalse;
    GEBool bKeep = g_bMenuKeepTimeMultiplier ? GETrue : GEFalse;
    if (bEnabled == g_Settings.bEnabled && bKeep == g_Settings.bKeepTimeMultiplier)
        return;
    g_Settings.bEnabled = bEnabled;
    g_Settings.bKeepTimeMultiplier = bKeep;
    Log("menu: now Enabled=%d KeepTimeMultiplier=%d", bEnabled, bKeep);
}

void __cdecl MenuSave()
{
    SyncMenuSettings();
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\AutoSteal.ini", MAX_PATH, strPath, nullptr))
        return;
    bool bOk = ::WritePrivateProfileStringA("Main", "Enabled", g_Settings.bEnabled ? "true" : "false", strPath) != 0;
    bOk = ::WritePrivateProfileStringA("Main", "KeepTimeMultiplier",
                                       g_Settings.bKeepTimeMultiplier ? "true" : "false", strPath) != 0 &&
          bOk;
    if (bOk)
        Log("menu: saved to Ini\\AutoSteal.ini: Enabled=%d KeepTimeMultiplier=%d", g_Settings.bEnabled,
            g_Settings.bKeepTimeMultiplier);
    else
        Log("menu: saving to %s FAILED (error %lu) - the values stay active until the game is closed", strPath,
            ::GetLastError());
}

// Same way as the other mods: script DLLs load alphabetically, so load the menu DLL first.
void RegisterMenu()
{
    g_bMenuEnabled = g_Settings.bEnabled != GEFalse;
    g_bMenuKeepTimeMultiplier = g_Settings.bKeepTimeMultiplier != GEFalse;
    if (::GetFileAttributesA("scripts\\Script_ScriptsMenu.dll") == INVALID_FILE_ATTRIBUTES)
    {
        Log("menu: Script_ScriptsMenu.dll not installed - no page in the scripts menu (F10)");
        return;
    }
    GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll");
    HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
    if (!hMenu)
        return;
    auto pRegister =
        reinterpret_cast<scriptsmenu::FRegisterScriptMenu>(::GetProcAddress(hMenu, "RegisterScriptMenu"));
    if (!pRegister)
    {
        Log("menu: Script_ScriptsMenu.dll has no RegisterScriptMenu - no page in the scripts menu");
        return;
    }
    pRegister(&g_Menu);
    g_bMenuRegistered = GETrue;
    Log("menu: page 'AutoSteal' registered in the scripts menu (F10)");
}

GELPCChar Text(bCString const &a_str)
{
    GELPCChar p = a_str.GetText();
    return p ? p : "?";
}

// ---- finding QuickLoot's code ------------------------------------------------------------------------------

struct Image
{
    GEU8 const *pBase = nullptr;
    DWORD dwSize = 0;

    GEBool Contains(DWORD a_dwAddress) const
    {
        DWORD dwBase = reinterpret_cast<DWORD>(pBase);
        return a_dwAddress >= dwBase && a_dwAddress < dwBase + dwSize;
    }

    // Calls a_Test(p, a_dwLeft) at every byte of every executable section (a_dwLeft = bytes left in it).
    template <typename F>
    void ForEachCodeByte(F a_Test) const
    {
        auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(pBase);
        auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(pBase + pDos->e_lfanew);
        IMAGE_SECTION_HEADER const *pSection = IMAGE_FIRST_SECTION(pNt);
        for (WORD s = 0; s < pNt->FileHeader.NumberOfSections; s++, pSection++)
        {
            if (!(pSection->Characteristics & IMAGE_SCN_MEM_EXECUTE))
                continue;
            GEU8 const *p = pBase + pSection->VirtualAddress;
            DWORD dwLen = pSection->Misc.VirtualSize;
            for (DWORD i = 0; i < dwLen; i++)
                a_Test(p + i, dwLen - i);
        }
    }

    unsigned Rva(void const *a_p) const
    {
        return static_cast<unsigned>(static_cast<GEU8 const *>(a_p) - pBase);
    }
};

DWORD ReadAddress(GEU8 const *a_p)
{
    DWORD dw;
    std::memcpy(&dw, a_p, 4);
    return dw;
}

// Autoloot toggle (hotkey handler): 80 3D <flag> 00 | C6 05 <other> 01 | 0F 94 05 <flag>
GEU8 const *FindToggle(Image const &a_Image)
{
    GEU8 const *pFound = nullptr;
    int iMatches = 0;
    a_Image.ForEachCodeByte([&](GEU8 const *p, DWORD a_dwLeft) {
        if (a_dwLeft < 21 || p[0] != 0x80 || p[1] != 0x3D || p[6] != 0x00 || p[7] != 0xC6 || p[8] != 0x05 ||
            p[13] != 0x01 || p[14] != 0x0F || p[15] != 0x94 || p[16] != 0x05)
            return;
        DWORD dwFlag = ReadAddress(p + 2);
        if (dwFlag != ReadAddress(p + 17) || !a_Image.Contains(dwFlag))
            return;
        pFound = reinterpret_cast<GEU8 const *>(dwFlag);
        iMatches++;
    });
    if (iMatches != 1)
        Log("quickloot: autoloot toggle not found (%d matches)", iMatches);
    return iMatches == 1 ? pFound : nullptr;
}

// Manual steal check (sleeping-NPC branch):
//   80 3D <steal> 00 | 74 xx | 68 <"Perk_MasterThief"> ... (up to 0x60 bytes)
//   83 F8 03 | 75 xx | 80 3D <combat> 00          ; AniState == Sneak, then "hero in combat"
void FindStealFlags(Image const &a_Image)
{
    int iMatches = 0;
    a_Image.ForEachCodeByte([&](GEU8 const *p, DWORD a_dwLeft) {
        if (a_dwLeft < 0x70 || p[0] != 0x80 || p[1] != 0x3D || p[6] != 0x00 || p[7] != 0x74 || p[9] != 0x68)
            return;
        DWORD dwSteal = ReadAddress(p + 2);
        DWORD dwString = ReadAddress(p + 10);
        if (!a_Image.Contains(dwSteal) || !a_Image.Contains(dwString) ||
            std::memcmp(reinterpret_cast<void const *>(dwString), "Perk_MasterThief", 17) != 0)
            return;
        for (DWORD j = 14; j + 12 <= 0x70; j++)
        {
            GEU8 const *q = p + j;
            if (q[0] != 0x83 || q[1] != 0xF8 || q[2] != 0x03 || q[3] != 0x75 || q[5] != 0x80 || q[6] != 0x3D ||
                q[11] != 0x00)
                continue;
            DWORD dwCombat = ReadAddress(q + 7);
            if (!a_Image.Contains(dwCombat))
                continue;
            g_pQuickLootSteal = reinterpret_cast<GEU8 const *>(dwSteal);
            g_pQuickLootCombat = reinterpret_cast<GEU8 const *>(dwCombat);
            iMatches++;
            break;
        }
    });
    if (iMatches != 1)
    {
        g_pQuickLootSteal = g_pQuickLootCombat = nullptr;
        Log("quickloot: steal check not found (%d matches)", iMatches);
    }
}

// Autoloot function. It starts with
//   55 | 8B EC | 81 EC <frame> | 80 3D <combat> 00 | 53 56 57
// (push ebp; mov ebp, esp; sub esp, frame; cmp byte ptr [hero in combat], 0; push ebx/esi/edi). No other
// function starts with a check of the combat flag.
GELPVoid FindAutoLoot(Image const &a_Image)
{
    GELPVoid pFound = nullptr;
    int iMatches = 0;
    DWORD dwCombat = reinterpret_cast<DWORD>(g_pQuickLootCombat);
    a_Image.ForEachCodeByte([&](GEU8 const *p, DWORD a_dwLeft) {
        if (a_dwLeft < 19 || p[0] != 0x55 || p[1] != 0x8B || p[2] != 0xEC || p[3] != 0x81 || p[4] != 0xEC ||
            p[9] != 0x80 || p[10] != 0x3D || p[15] != 0x00 || p[16] != 0x53 || p[17] != 0x56 || p[18] != 0x57)
            return;
        if (ReadAddress(p + 11) != dwCombat)
            return;
        pFound = const_cast<GEU8 *>(p);
        iMatches++;
    });
    if (iMatches != 1)
        Log("quickloot: autoloot function not found (%d matches)", iMatches);
    return iMatches == 1 ? pFound : nullptr;
}

void FindQuickLoot()
{
    g_bQuickLootSearched = GETrue;
    HMODULE hModule = ::GetModuleHandleA("Script_QuickLoot.dll");
    if (!hModule)
    {
        Log("quickloot: Script_QuickLoot.dll not loaded - mod does nothing");
        return;
    }
    Image Img;
    Img.pBase = reinterpret_cast<GEU8 const *>(hModule);
    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(Img.pBase);
    Img.dwSize = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(Img.pBase + pDos->e_lfanew)->OptionalHeader.SizeOfImage;

    g_pQuickLootToggle = FindToggle(Img);
    FindStealFlags(Img);
    if (g_pQuickLootSteal)
        g_pAutoLoot = FindAutoLoot(Img);
    if (!g_pQuickLootToggle || !g_pQuickLootSteal || !g_pAutoLoot)
    {
        g_pAutoLoot = nullptr;
        Log("quickloot: unknown Script_QuickLoot.dll version - mod does nothing");
        return;
    }
    Log("quickloot: autoloot function +0x%X, toggle +0x%X (now %s), QuickLootSteal +0x%X (now %s), "
        "in-combat +0x%X",
        Img.Rva(g_pAutoLoot), Img.Rva(g_pQuickLootToggle), *g_pQuickLootToggle ? "on" : "off",
        Img.Rva(g_pQuickLootSteal), *g_pQuickLootSteal ? "on" : "off", Img.Rva(g_pQuickLootCombat));
}

// ---- robbing -----------------------------------------------------------------------------------------------

GEBool IsSleeping(Entity &a_Npc)
{
    bCString strTask = a_Npc.Routine.GetCurrentTask();
    GELPCChar p = strTask.GetText();
    return p && (_stricmp(p, "ZS_Sleep") == 0 || _stricmp(p, "ZS_MagicSleep") == 0);
}

// Called after every run of QuickLoot's autoloot, so all of autoloot's own conditions already hold.
void RobSleepersBody()
{
    static int s_iLastSteal = -1, s_iLastCombat = -1, s_iLastSneak = -1, s_iLastPerk = -1;
    static GEInt s_iLastSleepers = -1;

    int iSteal = *g_pQuickLootSteal ? 1 : 0;
    int iCombat = *g_pQuickLootCombat ? 1 : 0;
    Entity Player = Entity::GetPlayer();
    if (Player == None)
        return;
    int iSneak = static_cast<gEAniState>(Player.Routine.AniState) == gEAniState_Sneak ? 1 : 0;
    int iPerk = Player.Inventory.IsSkillActive(Template("Perk_MasterThief")) ? 1 : 0;
    if (iSteal != s_iLastSteal || iCombat != s_iLastCombat || iSneak != s_iLastSneak || iPerk != s_iLastPerk)
    {
        s_iLastSteal = iSteal;
        s_iLastCombat = iCombat;
        s_iLastSneak = iSneak;
        s_iLastPerk = iPerk;
        Log("state: autoloot running; QuickLootSteal %s, in combat %s, sneaking %s, Perk_MasterThief %s",
            iSteal ? "on" : "OFF", iCombat ? "YES" : "no", iSneak ? "yes" : "NO", iPerk ? "yes" : "NO");
    }
    if (!iSteal || iCombat || !iSneak || !iPerk)
        return;

    GEInt iSleepers = 0;
    bTObjArray<Entity> arrNpcs = Entity::GetNPCs();
    for (GEInt i = 0; i < arrNpcs.GetCount(); i++)
    {
        Entity &Npc = arrNpcs[i];
        if (Npc == None || Npc == Player || !Npc.IsNPC() || Npc.IsDead() || Npc.IsDown())
            continue;
        GEFloat fDist = Player.GetDistanceTo(Npc);
        if (fDist > AUTOLOOT_RANGE || !IsSleeping(Npc))
            continue;
        iSleepers++;
        if (!Player.IsFreeLOS(Npc, GETrue))
            continue;
        if (!Npc.Inventory.IsValid())
            continue;

        GEInt iBefore = Npc.Inventory.GetStackCount();
        GEBool bGenerated = GEFalse;
        if (!Npc.Inventory.IsGeneratedPlunder())
            bGenerated = Npc.Inventory.GeneratePlunderInvFromTreasureSets();
        GEInt iGenerated = Npc.Inventory.GetStackCount();
        if (iGenerated <= 0)
            continue;
        Npc.Inventory.TransferAllTo(Player);
        GEInt iAfter = Npc.Inventory.GetStackCount();
        if (iAfter != iGenerated)
            g_dwLastRob = ::GetTickCount() | 1; // never 0
        if (iAfter != iGenerated || bGenerated)
        {
            bCString strName = Npc.GetName();
            Log("robbed %s at %.1f m: %d of %d stack(s) taken, %d left%s", Text(strName), fDist / 100.0f,
                iGenerated - iAfter, iGenerated, iAfter,
                bGenerated ? (iGenerated != iBefore ? " (plunder generated)" : " (plunder generated, empty)") : "");
        }
    }
    if (iSleepers != s_iLastSleepers)
    {
        s_iLastSleepers = iSleepers;
        Log("state: sleeping NPCs within %.1f m: %d", AUTOLOOT_RANGE / 100.0f, iSleepers);
    }
}

void RobSleepers()
{
    __try
    {
        RobSleepersBody();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int s_iCount = 0;
        if (s_iCount++ < 5)
            Log("rob: exception - ignored");
    }
}

mCFunctionHook Hook_AutoLoot;
void GE_STDCALL AutoLoot(GELPVoid a_pFocus)
{
    Hook_AutoLoot.GetOriginalFunction(&AutoLoot)(a_pFocus);
    if (!g_Settings.bEnabled)
        return;
    static DWORD s_dwLast = 0;
    DWORD dwNow = ::GetTickCount();
    if (dwNow - s_dwLast < MIN_INTERVAL)
        return;
    s_dwLast = dwNow;
    RobSleepers();
}

// ---- Debug=true --------------------------------------------------------------------------------------------

void DumpInventory(Entity &a_Npc, char const *a_strWhy)
{
    PSInventory &Inv = a_Npc.Inventory;
    bCString strName = a_Npc.GetName();
    bCString strTask = a_Npc.Routine.GetCurrentTask();
    GEInt iCount = Inv.GetStackCount();
    Log("debug: %s %s (task %s, plunder generated %s): %d stack(s)", a_strWhy, Text(strName), Text(strTask),
        Inv.IsGeneratedPlunder() ? "yes" : "no", iCount);
    for (GEInt i = 0; i < iCount; i++)
    {
        bCString strItem = Inv.GetName(i);
        Log("debug:   [%2d] %-28s x%-4d slot=%d category=%d merchandise=%d", i, Text(strItem), Inv.GetAmount(i),
            static_cast<int>(Inv.GetSlotFromStack(i)), static_cast<int>(Inv.GetCategory(i)),
            Inv.IsStackMerchandise(i) ? 1 : 0);
    }
}

// Logs the inventory of the nearest NPC whenever that NPC or its inventory changes.
void DebugWatch(Entity &a_Player)
{
    static eCEntity *s_pLast = nullptr;
    static GEInt s_iLastSignature = -1;

    Entity Nearest;
    GEFloat fBest = 1000.0f;
    bTObjArray<Entity> arrNpcs = Entity::GetNPCs();
    for (GEInt i = 0; i < arrNpcs.GetCount(); i++)
    {
        Entity &Npc = arrNpcs[i];
        if (Npc == None || Npc == a_Player || !Npc.IsNPC())
            continue;
        GEFloat fDist = a_Player.GetDistanceTo(Npc);
        if (fDist < fBest)
        {
            fBest = fDist;
            Nearest = Npc;
        }
    }
    if (Nearest == None)
        return;
    PSInventory &Inv = Nearest.Inventory;
    GEInt iSignature = Inv.GetStackCount() * 100000;
    for (GEInt i = 0; i < Inv.GetStackCount(); i++)
        iSignature += Inv.GetAmount(i) * 7 + static_cast<GEInt>(Inv.GetSlotFromStack(i)) * 13 + i;
    eCEntity *pInstance = Nearest.GetInstance();
    if (pInstance == s_pLast && iSignature == s_iLastSignature)
        return;
    DumpInventory(Nearest, pInstance == s_pLast ? "CHANGED" : "nearest NPC");
    Log("debug:   distance %.1f m, dead=%d down=%d", fBest / 100.0f, Nearest.IsDead() ? 1 : 0,
        Nearest.IsDown() ? 1 : 0);
    s_pLast = pInstance;
    s_iLastSignature = iSignature;
}

// F11: re-read the settings, list sleeping NPCs within 60 m, teleport the hero to the nearest one.
void DebugTeleport(Entity &a_Player)
{
    LoadSettings();
    Entity Best;
    GEFloat fBest = 6000.0f;
    bTObjArray<Entity> arrNpcs = Entity::GetNPCs();
    for (GEInt i = 0; i < arrNpcs.GetCount(); i++)
    {
        Entity &Npc = arrNpcs[i];
        if (Npc == None || Npc == a_Player || !Npc.IsNPC() || Npc.IsDead() || Npc.IsDown() || !IsSleeping(Npc))
            continue;
        GEFloat fDist = a_Player.GetDistanceTo(Npc);
        if (fDist > 6000.0f)
            continue;
        bCString strName = Npc.GetName();
        Log("debug: F11 sleeper %s at %.1f m", Text(strName), fDist / 100.0f);
        if (fDist < fBest)
        {
            fBest = fDist;
            Best = Npc;
        }
    }
    if (Best == None)
    {
        Log("debug: F11 no sleeping NPC within 60 m");
        return;
    }
    bCString strName = Best.GetName();
    GEBool bOk = a_Player.Teleport(Best);
    Log("debug: F11 teleport to %s: %s", Text(strName), bOk ? "ok" : "FAILED");
}

void DebugTickBody()
{
    Entity Player = Entity::GetPlayer();
    if (Player == None)
        return;
    static GEBool s_bF11Down = GEFalse;
    GEBool bF11 = (::GetAsyncKeyState(VK_F11) & 0x8000) != 0 && ::GetForegroundWindow() != nullptr;
    if (bF11 && !s_bF11Down)
        DebugTeleport(Player);
    s_bF11Down = bF11;
    DebugWatch(Player);
    static int s_iLastToggle = -1;
    if (g_pQuickLootToggle && (*g_pQuickLootToggle ? 1 : 0) != s_iLastToggle)
    {
        s_iLastToggle = *g_pQuickLootToggle ? 1 : 0;
        Log("debug: QuickLoot autoloot toggle %s", s_iLastToggle ? "ON" : "OFF");
    }
}

void DebugTick()
{
    __try
    {
        DebugTickBody();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int s_iCount = 0;
        if (s_iCount++ < 5)
            Log("debug: exception - ignored");
    }
}

// ---- keeping TimeMultiplier on ------------------------------------------------------------------------------
//
// Script_TimeMultiplier.dll (hotkey F) switches its speed-up off for good, in its per-frame update, as soon as a
// menu, any page (inventory, ...) or an info (dialog, NPC comment) is open. KeepTimeMultiplier=true switches it
// back on when such a turn-off came from an info, or within ROB_GRACE ms after this mod robbed someone, once no
// info and no page is open any more. A turn-off by a menu or a page alone (inventory, map, ...) stays as it was;
// so does everything the player does with F.

DWORD const ROB_GRACE = 3000; // ms

GEU8 *g_pTimeMultiplierOn = nullptr; // TimeMultiplier's "speed-up on" flag
GELPVoid g_pTimeMultiplierUpdate = nullptr;
GEBool g_bRestorePending = GEFalse;

struct GameState
{
    GEBool bMenu = GEFalse, bPage = GEFalse, bInfo = GEFalse;
};

GameState GetGameState()
{
    GameState State;
    gCGUIManager *pGui = gCSession::GetInstance().GetGUIManager();
    if (pGui)
    {
        State.bMenu = pGui->IsMenuOpen();
        State.bPage = pGui->IsAnyPageOpen();
    }
    gCInfoManager_PS *pInfo = gCInfoManager_PS::GetInstance();
    State.bInfo = pInfo && *(reinterpret_cast<GEU8 const *>(pInfo) + 0x14); // m_bIsRunning (sdk assert)
    return State;
}

void LogTurnOff(GameState const &a_State, DWORD a_dwSinceRob, char const *a_strVerdict)
{
    char strInfo[160] = "-";
    gCInfoManager_PS *pInfoManager = gCInfoManager_PS::GetInstance();
    if (a_State.bInfo && pInfoManager)
    {
        gCInfo_PS *pInfo = pInfoManager->GetCurrentInfo();
        // gCInfo_PS::m_strName at +0x0c (sdk assert)
        bCString const *pName = pInfo ? reinterpret_cast<bCString const *>(reinterpret_cast<GEU8 *>(pInfo) + 0x0c)
                                      : nullptr;
        gCEntity *pPartner = pInfoManager->GetDialogPartnerNPC();
        bCString strPartner = pPartner ? Entity(pPartner).GetName() : bCString("-");
        std::snprintf(strInfo, sizeof(strInfo), "%s with %s", pName ? Text(*pName) : "?", Text(strPartner));
    }
    char strRob[32] = "never";
    if (g_dwLastRob)
        std::snprintf(strRob, sizeof(strRob), "%lu ms ago", a_dwSinceRob);
    Log("timemultiplier: switched itself off - menu %s, page %s, info %s; last robbing %s -> %s",
        a_State.bMenu ? "OPEN" : "no", a_State.bPage ? "OPEN" : "no", a_State.bInfo ? strInfo : "no", strRob,
        a_strVerdict);
}

void KeepTimeMultiplierBody(GEU8 a_u8Before)
{
    if (!g_Settings.bKeepTimeMultiplier)
    {
        g_bRestorePending = GEFalse;
        return;
    }
    GEU8 u8After = *g_pTimeMultiplierOn;
    if (a_u8Before && !u8After)
    {
        GameState State = GetGameState();
        DWORD dwSinceRob = ::GetTickCount() - g_dwLastRob;
        GEBool bRobbing = g_dwLastRob != 0 && dwSinceRob < ROB_GRACE;
        g_bRestorePending = !State.bMenu && (State.bInfo || bRobbing);
        LogTurnOff(State, dwSinceRob, g_bRestorePending ? "will switch it back on" : "stays off");
        return;
    }
    if (!g_bRestorePending)
        return;
    if (u8After)
    {
        g_bRestorePending = GEFalse; // switched on with F meanwhile
        Log("timemultiplier: switched on by the player");
        return;
    }
    GameState State = GetGameState();
    if (State.bMenu)
    {
        g_bRestorePending = GEFalse;
        Log("timemultiplier: menu opened - stays off");
        return;
    }
    if (State.bInfo || State.bPage)
        return;
    *g_pTimeMultiplierOn = 1;
    g_bRestorePending = GEFalse;
    Log("timemultiplier: switched back on");
}

mCFunctionHook Hook_TimeMultiplierUpdate;
void GE_STDCALL TimeMultiplierUpdate()
{
    GEU8 u8Before = *g_pTimeMultiplierOn;
    Hook_TimeMultiplierUpdate.GetOriginalFunction(&TimeMultiplierUpdate)();
    __try
    {
        KeepTimeMultiplierBody(u8Before);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int s_iCount = 0;
        if (s_iCount++ < 5)
            Log("timemultiplier: exception - ignored");
    }
}

// In TimeMultiplier's update:  A0 <on> | 84 C0 | 74 xx | 32 C0 | A2 <on>   (if (on) on = false)
// The update function is the nearest  55 8B EC 83 E4 F8  before it.
void FindTimeMultiplier()
{
    HMODULE hModule = ::GetModuleHandleA("Script_TimeMultiplier.dll");
    if (!hModule)
    {
        Log("timemultiplier: not loaded - nothing to keep on");
        return;
    }
    Image Img;
    Img.pBase = reinterpret_cast<GEU8 const *>(hModule);
    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(Img.pBase);
    Img.dwSize = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(Img.pBase + pDos->e_lfanew)->OptionalHeader.SizeOfImage;

    GEU8 const *pSwitchOff = nullptr;
    DWORD dwFlag = 0;
    int iMatches = 0;
    Img.ForEachCodeByte([&](GEU8 const *p, DWORD a_dwLeft) {
        if (a_dwLeft < 15 || p[0] != 0xA0 || p[5] != 0x84 || p[6] != 0xC0 || p[7] != 0x74 || p[9] != 0x32 ||
            p[10] != 0xC0 || p[11] != 0xA2)
            return;
        DWORD dw = ReadAddress(p + 1);
        if (dw != ReadAddress(p + 12) || !Img.Contains(dw))
            return;
        pSwitchOff = p;
        dwFlag = dw;
        iMatches++;
    });
    GEU8 const *pUpdate = nullptr;
    if (iMatches == 1)
        for (GEU8 const *q = pSwitchOff; q > pSwitchOff - 0x400 && q >= Img.pBase; q--)
            if (q[0] == 0x55 && q[1] == 0x8B && q[2] == 0xEC && q[3] == 0x83 && q[4] == 0xE4 && q[5] == 0xF8)
            {
                pUpdate = q;
                break;
            }
    if (!pUpdate)
    {
        Log("timemultiplier: unknown Script_TimeMultiplier.dll version (%d matches) - not kept on", iMatches);
        return;
    }
    g_pTimeMultiplierOn = reinterpret_cast<GEU8 *>(dwFlag);
    g_pTimeMultiplierUpdate = const_cast<GEU8 *>(pUpdate);
    Log("timemultiplier: update +0x%X, on-flag +0x%X (now %s)", Img.Rva(pUpdate), Img.Rva(g_pTimeMultiplierOn),
        *g_pTimeMultiplierOn ? "on" : "off");
}

// ---- installing --------------------------------------------------------------------------------------------

// gCSession::Process runs every frame. It is used to hook QuickLoot once it is loaded (script DLLs load in no
// fixed order), and for Debug=true.
mCFunctionHook Hook_Process;
void GE_STDCALL Process(gCSession *a_pThis)
{
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
    SyncMenuSettings();
    if (!g_bQuickLootSearched)
    {
        FindQuickLoot();
        if (g_pAutoLoot)
        {
            g_bHooked = Hook_AutoLoot.Prepare(g_pAutoLoot, &AutoLoot).ThisCall().Hook();
            Log(g_bHooked ? "install: QuickLoot autoloot hooked - ready"
                          : "install: hook on QuickLoot autoloot FAILED - mod does nothing");
        }
        {
            FindTimeMultiplier();
            if (g_pTimeMultiplierUpdate)
                Log(Hook_TimeMultiplierUpdate.Prepare(g_pTimeMultiplierUpdate, &TimeMultiplierUpdate).Hook()
                        ? "install: TimeMultiplier update hooked - keeps the speed-up on"
                        : "install: hook on TimeMultiplier update FAILED");
        }
    }
    if (g_Settings.bDebug)
    {
        static DWORD s_dwLast = 0;
        DWORD dwNow = ::GetTickCount();
        if (dwNow - s_dwLast >= 500)
        {
            s_dwLast = dwNow;
            DebugTick();
        }
    }
}

void Install()
{
    GELPVoid pTarget = ::GetModuleHandleA("Game.dll") ? PROC_Game("?Process@gCSession@@UAEXXZ") : nullptr;
    if (!pTarget || !Hook_Process.Prepare(pTarget, &Process).ThisCall().Hook())
    {
        Log("install: hook gCSession::Process FAILED - mod disabled");
        return;
    }
    Log("install: ok - waiting for QuickLoot");
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("AutoSteal.log", "w");
    Log("Script_AutoSteal " AST_VERSION_STRING);
    LoadSettings();
    RegisterMenu();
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

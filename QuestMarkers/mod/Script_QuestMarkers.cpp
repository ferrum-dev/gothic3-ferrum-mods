// Script_QuestMarkers.dll - quest map: who you can turn finished quests in to, and where to find them.
//
// A hotkey (default J) opens a full-screen map window: the game is paused (like the U map of Script_ItemMap),
// the mouse cursor is shown, and the map shows a marker for every NPC that will accept a finished quest right now
// (green "?"), plus optional layers: finished but turn-in still locked (orange), running quests (yellow) and quests
// that can be taken (blue "!"). On the left, a list sorted by region (nearest region first): quest - NPC - XP.
// Wheel = zoom (over the list: scroll), drag = pan, click on a list line = show it on the map,
// Space / middle button / the "[к себе]" button at the bottom right = centre on the player (1.8.0),
// markers in the world over the NPCs with what to do and the distance (1.9.0, legend "Метки в мире"),
// click on a legend line = switch that layer on/off. Hotkey or Esc closes the window.
//
// Data: gCQuestManager_PS (status of every quest) + gCInfoManager_PS (the dialog infos). An info with the quest's
// name and condition type Success/Delivery/PartDelivery is a turn-in; gCInfo_PS::IsAvailable() tells whether the
// game would offer it now. Read-only: nothing in the game is changed (see research.md, diagnostics run 1).
//
// Map image: Data\_compiledImage\ItemMap\G3WorldMap.jpg when Script_ItemMap is installed (not shipped with this mod),
// else the game's own G3_Map_World.tga. World bounds of both are known (research.md).
//
// Drawing: hook of the exported CFFGFCWnd::OnPaint (GFC.dll), like Script_ItemMap: the desktop window (ID -1) paints
// first each frame, then its children; the map is drawn after the last child, so it is on top of the HUD.
// Everything inside the hook runs in __try: an exception must never reach Script_ItemMap's OnPaint guard
// (it switches the U map off). An exception closes the window (the game is resumed); only 3 exceptions in a row
// (no normal close and no 600 clean frames in between) switch the mod off until the game is restarted (logged).
// Memory: the big ItemMap image is loaded only with Ini MinFreeMB of free address space, the cost is logged.
//
// Settings: Ini\QuestMarkers.ini [Main]. Log: QuestMarkers.log in the game folder.

#include <g3sdk/Engine.h>
#include <g3sdk/GFC.h>
#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>

#include "QuestMarkersLogic.h"
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <wincodec.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#define QM_VERSION "1.13.57"

namespace
{

int const MAX_EXCEPTIONS = 3;

// --- log -----------------------------------------------------------------------------------------------------------

FILE *g_pLog = nullptr;
// QM_CORE (hot-reload core): the loader owns the log file; lines go through its function
typedef void(__cdecl *QMLogFn)(char const *a_strLine);
QMLogFn g_pfnHostLog = nullptr;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog && !g_pfnHostLog)
        return;
    // one fputs per line: the small-map thread logs too, and the CRT locks the stream per call
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    char strLine[1024];
    int n = std::snprintf(strLine, sizeof(strLine), "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
    va_list args;
    va_start(args, a_strFormat);
    int m = std::vsnprintf(strLine + n, sizeof(strLine) - n - 1, a_strFormat, args);
    va_end(args);
    n = m < 0 ? n : std::min<int>(n + m, static_cast<int>(sizeof(strLine)) - 2);
    strLine[n] = '\n';
    strLine[n + 1] = 0;
    if (g_pfnHostLog)
    {
        g_pfnHostLog(strLine);
        return;
    }
    std::fputs(strLine, g_pLog);
    std::fflush(g_pLog);
}

std::string Narrow(std::wstring const &a_str)
{
    if (a_str.empty())
        return std::string();
    int n = ::WideCharToMultiByte(CP_UTF8, 0, a_str.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1)
        ::WideCharToMultiByte(CP_UTF8, 0, a_str.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring Widen(char const *a_str)
{
    std::wstring s;
    for (; a_str && *a_str; ++a_str)
        s += static_cast<wchar_t>(static_cast<unsigned char>(*a_str));
    return s;
}

std::string Lower(char const *a_str)
{
    std::string s(a_str ? a_str : "");
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// --- settings ------------------------------------------------------------------------------------------------------

enum EKind
{
    EKind_Ready,   // turn-in available now
    EKind_Blocked, // quest solved (Success); its NPC has a talk after it (reward, continuation)
    EKind_Running, // quest running, NPC to report to
    EKind_Target,  // target of a running quest (whom to find / kill / defeat, where to bring someone)
    EKind_Take,    // quest can be taken
    EKind_Count
};
static_assert(EKind_Ready == qml::EAct_Ready && EKind_Blocked == qml::EAct_Blocked && EKind_Running == qml::EAct_Running &&
                  EKind_Target == qml::EAct_Target && EKind_Take == qml::EAct_Take,
              "QuestMarkersLogic.h EActKind must follow EKind");

struct SSettings
{
    GEBool bEnabled = GETrue;
    char strHotkey[32] = "J";
    int iHotkeyCode = 0;
    int iEscCode = 0;
    GEBool arrShow[EKind_Count] = {GETrue, GETrue, GEFalse, GETrue, GEFalse};
    GEBool bGroup = GETrue; // markers close together on the screen are shown as one group with a number
    GEBool bListCollapsed = GETrue; // the list shows places only; a click on a place opens its quests
    GEBool bHideHud = GETrue; // HUD windows (compass, bars) are not painted while the map is open
    char strMapImage[16] = "auto"; // auto | itemmap | game
    char strFontName[64] = "Arial";
    int iFontSize = 0; // 0 = from screen height
    int iScrollLines = 1;     // list lines per wheel notch (1.0.x: 3)
    GEFloat fZoomStep = 1.1f; // zoom factor per wheel notch (1.0.x: 1.25, and a notch could count twice)
    int iMinFreeMB = 600; // the big ItemMap image is loaded only with at least this much free address space
    GEBool bWorldMarkers = GETrue; // markers over the NPCs in the world (1.9.0)
    int iWorldRadius = 60;         // metres; a quest chosen on the map is shown at any distance
    int iWorldText = 1;            // 0 never (icons only), 1 when looked at, 2 always (1.9.2)
    int iWorldTextSize = 120;      // % of the map font for the text of the world markers (1.9.1)
    unsigned uHideTargets = 0;     // target groups switched off in the legend, bits of qml::ETargetIcon (1.12.1)
};
SSettings g_Settings;
char g_strIniPath[MAX_PATH] = "";

char const *const g_arrShowKeys[EKind_Count] = {"ShowReady", "ShowBlocked", "ShowRunning", "ShowTargets",
                                                       "ShowTake"};

GEBool ParseBool(char const *a_str, GEBool a_bDefault)
{
    if (!a_str || !*a_str)
        return a_bDefault;
    if (!lstrcmpiA(a_str, "1") || !lstrcmpiA(a_str, "true") || !lstrcmpiA(a_str, "yes") || !lstrcmpiA(a_str, "on"))
        return GETrue;
    if (!lstrcmpiA(a_str, "0") || !lstrcmpiA(a_str, "false") || !lstrcmpiA(a_str, "no") || !lstrcmpiA(a_str, "off"))
        return GEFalse;
    return a_bDefault;
}

void ReadSettings()
{
    if (!::GetFullPathNameA("Ini\\QuestMarkers.ini", MAX_PATH, g_strIniPath, nullptr))
        g_strIniPath[0] = 0;
    char const *p = g_strIniPath;
    if (::GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", p);
    char v[64];
    SSettings &s = g_Settings;
    ::GetPrivateProfileStringA("Main", "Enabled", "true", v, sizeof(v), p);
    s.bEnabled = ParseBool(v, GETrue);
    ::GetPrivateProfileStringA("Main", "Hotkey", "J", s.strHotkey, sizeof(s.strHotkey), p);
    for (int k = 0; k < EKind_Count; ++k)
    {
        ::GetPrivateProfileStringA("Main", g_arrShowKeys[k], "", v, sizeof(v), p);
        s.arrShow[k] = ParseBool(v, s.arrShow[k]);
    }
    ::GetPrivateProfileStringA("Main", "HideTargets", "", v, sizeof(v), p);
    s.uHideTargets = qml::ParseTargetMask(v);
    ::GetPrivateProfileStringA("Main", "HideHud", "true", v, sizeof(v), p);
    s.bHideHud = ParseBool(v, GETrue);
    ::GetPrivateProfileStringA("Main", "ListCollapsed", "true", v, sizeof(v), p);
    s.bListCollapsed = ParseBool(v, GETrue);
    ::GetPrivateProfileStringA("Main", "GroupByPlace", "true", v, sizeof(v), p);
    s.bGroup = ParseBool(v, GETrue);
    ::GetPrivateProfileStringA("Main", "MapImage", "auto", s.strMapImage, sizeof(s.strMapImage), p);
    ::GetPrivateProfileStringA("Main", "ScrollLines", "1", v, sizeof(v), p);
    s.iScrollLines = std::max(1, std::min(10, std::atoi(v)));
    ::GetPrivateProfileStringA("Main", "ZoomStep", "1.1", v, sizeof(v), p);
    s.fZoomStep = static_cast<GEFloat>(std::atof(v));
    if (!(s.fZoomStep >= 1.02f && s.fZoomStep <= 2.0f))
        s.fZoomStep = 1.1f;
    ::GetPrivateProfileStringA("Main", "MinFreeMB", "600", v, sizeof(v), p);
    s.iMinFreeMB = std::max(0, std::min(3000, std::atoi(v)));
    ::GetPrivateProfileStringA("Main", "FontName", "Arial", s.strFontName, sizeof(s.strFontName), p);
    if (!s.strFontName[0])
        lstrcpynA(s.strFontName, "Arial", sizeof(s.strFontName));
    ::GetPrivateProfileStringA("Main", "FontSize", "0", v, sizeof(v), p);
    s.iFontSize = std::atoi(v);
    if (s.iFontSize != 0)
        s.iFontSize = std::max(10, std::min(40, s.iFontSize));
    ::GetPrivateProfileStringA("Main", "WorldMarkers", "true", v, sizeof(v), p);
    s.bWorldMarkers = ParseBool(v, GETrue);
    ::GetPrivateProfileStringA("Main", "WorldRadius", "60", v, sizeof(v), p);
    s.iWorldRadius = std::max(5, std::min(2000, std::atoi(v)));
    ::GetPrivateProfileStringA("Main", "WorldText", "look", v, sizeof(v), p);
    s.iWorldText = !lstrcmpiA(v, "never") ? 0 : !lstrcmpiA(v, "always") ? 2 : 1;
    ::GetPrivateProfileStringA("Main", "WorldTextSize", "120", v, sizeof(v), p);
    s.iWorldTextSize = std::max(50, std::min(400, std::atoi(v)));
    Log("settings: Enabled=%d Hotkey=%s Show=%d%d%d%d%d MapImage=%s MinFreeMB=%d Font='%s' %d World=%d radius %d m text %d (%d%%)",
        s.bEnabled, s.strHotkey, s.arrShow[0], s.arrShow[1], s.arrShow[2], s.arrShow[3], s.arrShow[4], s.strMapImage,
        s.iMinFreeMB, s.strFontName, s.iFontSize, s.bWorldMarkers, s.iWorldRadius, s.iWorldText, s.iWorldTextSize);
}

void SaveListCollapsed()
{
    if (g_strIniPath[0])
        ::WritePrivateProfileStringA("Main", "ListCollapsed", g_Settings.bListCollapsed ? "true" : "false",
                                     g_strIniPath);
}

void SaveWorld()
{
    if (g_strIniPath[0])
        ::WritePrivateProfileStringA("Main", "WorldMarkers", g_Settings.bWorldMarkers ? "true" : "false", g_strIniPath);
}

void SaveGroup()
{
    if (g_strIniPath[0])
        ::WritePrivateProfileStringA("Main", "GroupByPlace", g_Settings.bGroup ? "true" : "false", g_strIniPath);
}

void SaveHideTargets()
{
    if (g_strIniPath[0])
        ::WritePrivateProfileStringA("Main", "HideTargets", qml::FormatTargetMask(g_Settings.uHideTargets).c_str(),
                                     g_strIniPath);
}

void SaveLayer(int a_iKind)
{
    if (g_strIniPath[0])
        ::WritePrivateProfileStringA("Main", g_arrShowKeys[a_iKind], g_Settings.arrShow[a_iKind] ? "true" : "false",
                                     g_strIniPath);
}

// 1.13.53: eCApplication::GetKeyboard returns the pointer at [app+594h] as a reference; it is null while the game
// closes, and the map window is still painted then (17.12.2026: 3 AV read 00000200 in eCKeyboard::KeyPressed on
// every exit, QuestMarkers switched itself off). The volatile copy keeps the compiler from dropping the null check.
eCKeyboard *AppKeyboard()
{
    eCKeyboard *volatile pKeyboard = &eCApplication::GetInstance().GetKeyboard();
    return pKeyboard;
}

// 1.13.54: GetMouse is a reference to an input device of eCApplication like GetKeyboard; it may be gone the same way
// while the game closes. The same volatile copy, so HandleInput can skip a frame without it.
eCMouse *AppMouse()
{
    eCMouse *volatile pMouse = &eCApplication::GetInstance().GetMouse();
    return pMouse;
}

int KeyCode(char const *a_strName)
{
    eCKeyboard *pKeyboard = AppKeyboard();
    return pKeyboard ? static_cast<int>(pKeyboard->GetKeyByName(bCString(a_strName))) : 0;
}

int g_iPlayerKeyCode = 0; // "to me" (Space)
GEBool g_bKeysPending = GEFalse; // 1.13.54: no engine keyboard at ResolveKeys - resolve again on a later frame

void ResolveKeys()
{
    // 1.13.54: without the keyboard every name resolves to 0; that is not a wrong Hotkey in the ini, so keep the
    // names and try again from Frame instead of falling back to J.
    if (!AppKeyboard())
    {
        if (!g_bKeysPending)
            Log("key: engine keyboard not available yet - keys are resolved on a later frame");
        g_bKeysPending = GETrue;
        return;
    }
    g_bKeysPending = GEFalse;
    g_iPlayerKeyCode = KeyCode("SPACE");
    if (g_iPlayerKeyCode <= 0)
        g_iPlayerKeyCode = KeyCode("SPACEBAR");
    Log("key: to-me key SPACE (code %d)", g_iPlayerKeyCode);
    g_Settings.iHotkeyCode = KeyCode(g_Settings.strHotkey);
    if (g_Settings.iHotkeyCode <= 0)
    {
        Log("key: Hotkey='%s' is not an engine key name - using J", g_Settings.strHotkey);
        lstrcpynA(g_Settings.strHotkey, "J", sizeof(g_Settings.strHotkey));
        g_Settings.iHotkeyCode = KeyCode("J");
    }
    g_Settings.iEscCode = KeyCode("ESC");
    if (g_Settings.iEscCode <= 0)
        g_Settings.iEscCode = KeyCode("ESCAPE");
    Log("key: Hotkey=%s (code %d), Esc code %d", g_Settings.strHotkey, g_Settings.iHotkeyCode, g_Settings.iEscCode);
}

// --- map image and projection --------------------------------------------------------------------------------------

struct SMapSource
{
    char const *strFile;
    GEFloat fLeftX, fWidthX; // u = (X - fLeftX) / fWidthX
    GEFloat fTopZ, fHeightZ; // v = (fTopZ - Z) / fHeightZ
    GEFloat fAspect;         // image width / height
};
// G3WorldMap.jpg of Script_ItemMap (4096 x 4231), bounds checked against NPC positions (research.md).
SMapSource const g_ItemMapSource = {"G3WorldMap.jpg", -242500.0f, 399500.0f, 199000.0f, 413000.0f, 4096.0f / 4231.0f};
// The game's world map (512 x 512), bounds = WorldTopLeft/WorldBottomRight of the template It_Map_World.
// 2048 x 2048 copy of G3WorldMap.jpg made once by this mod on the user's PC (see MakeSmallMap): the full image
// costs ~125 MB of the game's 32-bit address space (measured in 1.0.2), the copy about a quarter. Same bounds.
SMapSource const g_SmallSource = {"QM_WorldMap.jpg", -242500.0f, 399500.0f, 199000.0f, 413000.0f, 4096.0f / 4231.0f};
char const *const SMALL_MAP_SOURCE = "Data\\_compiledImage\\ItemMap\\G3WorldMap.jpg";
char const *const SMALL_MAP_TARGET = "Data\\_compiledImage\\QuestMarkers\\QM_WorldMap.jpg";
UINT const SMALL_MAP_SIZE = 2048;
SMapSource const g_GameSource = {"G3_Map_World.tga", -236415.9f, 357654.8f, 171127.9f, 357653.8f, 1.0f};

SMapSource const *g_pSource = nullptr;
CFFGFCBitmap *g_pMap = nullptr;

enum EImage
{
    EImage_Ready,
    EImage_Blocked,
    EImage_Running,
    EImage_Target,
    EImage_Take,
    EImage_Player,
    EImage_Ring,
    EImage_Panel,
    EImage_Black,
    EImage_Hilite,
    EImage_TKill, // quest target kinds (1.12.0), qml::ETargetIcon order from ETI_Kill
    EImage_TFight,
    EImage_TDrive,
    EImage_TEscort,
    EImage_TPlace,
    EImage_TTalk,
    EImage_TItem,
    EImage_TPlunder,
    EImage_TFree,
    EImage_TSpell,
    EImage_Done, // 1.13.15 grey tick: already talked
    EImage_Later, // 1.13.25 grey hourglass: nothing to talk about yet
    EImage_Count
};
static_assert(EImage_TSpell - EImage_TKill == qml::ETI_Spell - qml::ETI_Kill && qml::ETI_Spell + 1 == qml::ETI_Count,
              "target images follow qml::ETargetIcon");
char const *const g_arrImageFiles[EImage_Count] = {"QM_Ready.png",  "QM_Blocked.png", "QM_Running.png",
                                                   "QM_Target.png", "QM_Take.png",   "QM_Player.png",  "QM_Ring.png",
                                                   "QM_Panel.png",  "QM_Black.png",   "QM_Hilite.png",
                                                   "QM_T_Kill.png", "QM_T_Fight.png", "QM_T_Drive.png", "QM_T_Escort.png",
                                                   "QM_T_Place.png", "QM_T_Talk.png", "QM_T_Item.png", "QM_T_Plunder.png",
                                                   "QM_T_Free.png", "QM_T_Spell.png", "QM_Done.png",
                                                   "QM_Later.png"};
CFFGFCBitmap *g_arrImages[EImage_Count] = {};
GEBool g_bImagesTried = GEFalse;

CFFGFCBitmap *LoadBitmap(char const *a_strFile)
{
    CFFGFCBitmap *p = new CFFGFCBitmap();
    if (p->Create(bCString(a_strFile)) && p->IsAttached())
        return p;
    delete p;
    return nullptr;
}

// Free address space of the game process (32 bit): total and the largest single block, in MB.
// The game's out-of-memory crashes happen when no single block is big enough (save loading needs ~71 MB).
void VmStats(GEU32 &a_uFreeMB, GEU32 &a_uLargestMB)
{
    SYSTEM_INFO si;
    ::GetSystemInfo(&si);
    unsigned char *p = static_cast<unsigned char *>(si.lpMinimumApplicationAddress);
    unsigned char *pEnd = static_cast<unsigned char *>(si.lpMaximumApplicationAddress);
    unsigned long long uFree = 0, uLargest = 0;
    MEMORY_BASIC_INFORMATION mbi;
    while (p < pEnd && ::VirtualQuery(p, &mbi, sizeof(mbi)) == sizeof(mbi))
    {
        if (mbi.State == MEM_FREE)
        {
            uFree += mbi.RegionSize;
            uLargest = std::max<unsigned long long>(uLargest, mbi.RegionSize);
        }
        unsigned char *pNext = static_cast<unsigned char *>(mbi.BaseAddress) + mbi.RegionSize;
        if (pNext <= p)
            break;
        p = pNext;
    }
    a_uFreeMB = static_cast<GEU32>(uFree >> 20);
    a_uLargestMB = static_cast<GEU32>(uLargest >> 20);
}

CFFGFCBitmap *LoadBitmapMeasured(char const *a_strFile)
{
    GEU32 uFree0, uLarge0, uFree1, uLarge1;
    VmStats(uFree0, uLarge0);
    CFFGFCBitmap *p = LoadBitmap(a_strFile);
    VmStats(uFree1, uLarge1);
    Log("memory: %s %s - free %u -> %u MB (%+d MB), largest block %u -> %u MB", a_strFile,
        p ? "loaded" : "NOT loaded", uFree0, uFree1, static_cast<int>(uFree1) - static_cast<int>(uFree0), uLarge0,
        uLarge1);
    return p;
}

void LoadImages()
{
    if (g_bImagesTried)
        return;
    g_bImagesTried = GETrue;
    // MapImage: auto = small copy of the ItemMap image, else the game's map; itemmap = the full ItemMap image
    // (memory check first); game = the game's map
    GEBool bWantBig = lstrcmpiA(g_Settings.strMapImage, "itemmap") == 0;
    GEBool bWantSmall = lstrcmpiA(g_Settings.strMapImage, "game") != 0;
    if (bWantBig)
    {
        GEU32 uFree, uLargest;
        VmStats(uFree, uLargest);
        if (uFree < static_cast<GEU32>(g_Settings.iMinFreeMB))
        {
            Log("memory: only %u MB free (largest block %u MB) < MinFreeMB=%d - the full ItemMap image is not loaded",
                uFree, uLargest, g_Settings.iMinFreeMB);
            bWantBig = GEFalse;
        }
    }
    if (bWantBig && (g_pMap = LoadBitmapMeasured(g_ItemMapSource.strFile)) != nullptr)
        g_pSource = &g_ItemMapSource;
    else if (bWantSmall && ::GetFileAttributesA(SMALL_MAP_TARGET) != INVALID_FILE_ATTRIBUTES &&
             (g_pMap = LoadBitmapMeasured(g_SmallSource.strFile)) != nullptr)
        g_pSource = &g_SmallSource;
    else
    {
        if (bWantSmall && ::GetFileAttributesA(SMALL_MAP_TARGET) != INVALID_FILE_ATTRIBUTES)
            Log("images: QM_WorldMap.jpg exists but did not load - made in this session? It is used after a restart");
        if ((g_pMap = LoadBitmapMeasured(g_GameSource.strFile)) != nullptr)
            g_pSource = &g_GameSource;
    }
    Log("images: map %s", g_pSource ? g_pSource->strFile : "NOT LOADED (markers are drawn on black)");
    int iMissing = 0;
    for (int i = 0; i < EImage_Count; ++i)
        if (!(g_arrImages[i] = LoadBitmap(g_arrImageFiles[i])))
        {
            ++iMissing;
            Log("images: %s not found (Data\\_compiledImage\\QuestMarkers\\)", g_arrImageFiles[i]);
        }
    if (!iMissing)
        Log("images: %d icons ok", EImage_Count);
}

// Makes QM_WorldMap.jpg (2048 x 2048) from the user's own G3WorldMap.jpg with Windows Imaging Component.
// Runs once in a background thread at game start when the copy is missing; nothing of ItemMap is shipped.
HRESULT ScaleJpeg(wchar_t const *a_strIn, wchar_t const *a_strOut, UINT a_uSize)
{
    IWICImagingFactory *pFactory = nullptr;
    IWICBitmapDecoder *pDecoder = nullptr;
    IWICBitmapFrameDecode *pFrame = nullptr;
    IWICBitmapScaler *pScaler = nullptr;
    IWICStream *pStream = nullptr;
    IWICBitmapEncoder *pEncoder = nullptr;
    IWICBitmapFrameEncode *pOut = nullptr;
    IPropertyBag2 *pProps = nullptr;
    HRESULT hr = ::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory));
    if (SUCCEEDED(hr))
        hr = pFactory->CreateDecoderFromFilename(a_strIn, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                 &pDecoder);
    if (SUCCEEDED(hr))
        hr = pDecoder->GetFrame(0, &pFrame);
    if (SUCCEEDED(hr))
        hr = pFactory->CreateBitmapScaler(&pScaler);
    if (SUCCEEDED(hr))
        hr = pScaler->Initialize(pFrame, a_uSize, a_uSize, WICBitmapInterpolationModeFant);
    if (SUCCEEDED(hr))
        hr = pFactory->CreateStream(&pStream);
    if (SUCCEEDED(hr))
        hr = pStream->InitializeFromFilename(a_strOut, GENERIC_WRITE);
    if (SUCCEEDED(hr))
        hr = pFactory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &pEncoder);
    if (SUCCEEDED(hr))
        hr = pEncoder->Initialize(pStream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr))
        hr = pEncoder->CreateNewFrame(&pOut, &pProps);
    if (SUCCEEDED(hr) && pProps)
    {
        PROPBAG2 Option = {};
        Option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT Value;
        ::VariantInit(&Value);
        Value.vt = VT_R4;
        Value.fltVal = 0.92f;
        pProps->Write(1, &Option, &Value);
    }
    if (SUCCEEDED(hr))
        hr = pOut->Initialize(pProps);
    if (SUCCEEDED(hr))
        hr = pOut->SetSize(a_uSize, a_uSize);
    WICPixelFormatGUID Format = GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(hr))
        hr = pOut->SetPixelFormat(&Format);
    IWICFormatConverter *pConverter = nullptr;
    if (SUCCEEDED(hr))
        hr = pFactory->CreateFormatConverter(&pConverter);
    if (SUCCEEDED(hr))
        hr = pConverter->Initialize(pScaler, Format, WICBitmapDitherTypeNone, nullptr, 0.0,
                                    WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr))
        hr = pOut->WriteSource(pConverter, nullptr);
    if (SUCCEEDED(hr))
        hr = pOut->Commit();
    if (SUCCEEDED(hr))
        hr = pEncoder->Commit();
    for (IUnknown *p : std::initializer_list<IUnknown *>{pConverter, pProps, pOut, pEncoder, pStream, pScaler, pFrame,
                                                         pDecoder, pFactory})
        if (p)
            p->Release();
    return hr;
}

DWORD WINAPI SmallMapThread(LPVOID)
{
    HRESULT hrInit = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    wchar_t strIn[MAX_PATH], strTmp[MAX_PATH], strOut[MAX_PATH];
    ::MultiByteToWideChar(CP_ACP, 0, SMALL_MAP_SOURCE, -1, strIn, MAX_PATH);
    ::MultiByteToWideChar(CP_ACP, 0, SMALL_MAP_TARGET, -1, strOut, MAX_PATH);
    lstrcpynW(strTmp, strOut, MAX_PATH - 8);
    lstrcatW(strTmp, L".tmp");
    DWORD t0 = ::GetTickCount();
    HRESULT hr = ScaleJpeg(strIn, strTmp, SMALL_MAP_SIZE);
    BOOL bMoved = SUCCEEDED(hr) && ::MoveFileExW(strTmp, strOut, MOVEFILE_REPLACE_EXISTING);
    DWORD uError = bMoved ? 0 : ::GetLastError(); // 1.13.35: read before DeleteFileW overwrites it
    if (bMoved)
        Log("small map: QM_WorldMap.jpg %ux%u made from G3WorldMap.jpg in %lu ms (used from the next game start)",
            SMALL_MAP_SIZE, SMALL_MAP_SIZE, ::GetTickCount() - t0);
    else
    {
        ::DeleteFileW(strTmp); // our own temporary file
        Log("small map: FAILED (hr 0x%08lX, error %lu) - the game's own map is used", static_cast<unsigned long>(hr),
            uError);
    }
    if (SUCCEEDED(hrInit))
        ::CoUninitialize();
    return 0;
}

HANDLE g_hSmallMapThread = nullptr;

void MakeSmallMapIfNeeded()
{
    if (lstrcmpiA(g_Settings.strMapImage, "game") == 0)
        return;
    if (::GetFileAttributesA(SMALL_MAP_TARGET) != INVALID_FILE_ATTRIBUTES)
        return;
    if (::GetFileAttributesA(SMALL_MAP_SOURCE) == INVALID_FILE_ATTRIBUTES)
    {
        Log("small map: %s not found (Script_ItemMap not installed) - the game's own map is used", SMALL_MAP_SOURCE);
        return;
    }
    ::CreateDirectoryA("Data\\_compiledImage\\QuestMarkers", nullptr);
    // the handle is kept: a hot-reload core waits for the thread before it is unloaded
    g_hSmallMapThread = ::CreateThread(nullptr, 0, &SmallMapThread, nullptr, 0, nullptr);
    Log("small map: making QM_WorldMap.jpg in the background");
}

// --- quest data ----------------------------------------------------------------------------------------------------

GEU32 g_uExceptions = 0;
GEBool g_bAvailBroken = GEFalse;
qml::SAvailGate g_AvailGate = {0, 0};

void NoteException(char const *a_strWhere)
{
    ++g_uExceptions;
    if (g_uExceptions <= 10)
        Log("!!! exception in %s (#%u)", a_strWhere, g_uExceptions);
}

// 1.13.35: only IsAvailable's own exceptions, and only a burst (20 within a minute), turn it off
void NoteAvailException()
{
    NoteException("gCInfo_PS::IsAvailable");
    if (!g_bAvailBroken && qml::AvailGate(g_AvailGate, ::GetTickCount(), qml::kAvailMaxBroken))
    {
        g_bAvailBroken = GETrue;
        Log("!!! %u IsAvailable exceptions within a minute: IsAvailable is no longer called in this session",
            g_AvailGate.uCount);
    }
}

// names of the talks the player must know for this one (ConditionPlayerKnows), copied out; -1 on an exception
int SafePlayerKnows(gCInfo_PS *a_pInfo, char (*a_arrOut)[96], int a_iMax)
{
    __try
    {
        bTObjArray<bCString> const &arrKnows = a_pInfo->GetConditionPlayerKnows();
        int n = 0;
        for (GEInt k = 0; k < arrKnows.GetCount() && n < a_iMax; ++k)
        {
            char const *s = arrKnows[k].GetText();
            strncpy_s(a_arrOut[n], 96, s ? s : "", _TRUNCATE);
            ++n;
        }
        return n;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("player knows");
        return -1;
    }
}

GEU32 g_uAvailCalls = 0;     // 1.13.37: per collection - how much IsAvailable costs
LONGLONG g_llAvailTicks = 0;

// 1.13.55: where an IsAvailable exception comes from (first 10 only): code, address as module+offset, the info's name.
// A modpack whose condition scripts fail shows up here (module of the faulting code), instead of only a counter.
qml::SBadInfos g_BadInfos; // 1.13.55: infos whose IsAvailable threw; they are not asked again

LONG AvailExceptionFilter(EXCEPTION_POINTERS *a_pEx, gCInfo_PS const *a_pInfo)
{
    static unsigned s_uLogged = 0;
    if (s_uLogged >= 10)
        return EXCEPTION_EXECUTE_HANDLER;
    ++s_uLogged;
    char strModule[MAX_PATH] = "<no module>";
    DWORD_PTR uOffset = 0;
    DWORD uCode = 0;
    void *pAddr = nullptr;
    ULONG_PTR uInfo0 = 0, uInfo1 = 0;
    if (a_pEx && a_pEx->ExceptionRecord)
    {
        uCode = a_pEx->ExceptionRecord->ExceptionCode;
        pAddr = a_pEx->ExceptionRecord->ExceptionAddress;
        if (a_pEx->ExceptionRecord->NumberParameters >= 2)
        {
            uInfo0 = a_pEx->ExceptionRecord->ExceptionInformation[0];
            uInfo1 = a_pEx->ExceptionRecord->ExceptionInformation[1];
        }
    }
    HMODULE hMod = nullptr;
    if (pAddr && ::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      static_cast<LPCSTR>(pAddr), &hMod) && hMod)
    {
        char strPath[MAX_PATH] = "";
        ::GetModuleFileNameA(hMod, strPath, MAX_PATH);
        char const *pSlash = std::strrchr(strPath, '\\');
        strncpy_s(strModule, MAX_PATH, pSlash ? pSlash + 1 : strPath, _TRUNCATE);
        uOffset = reinterpret_cast<DWORD_PTR>(pAddr) - reinterpret_cast<DWORD_PTR>(hMod);
    }
    char strInfo[96] = "?";
    __try
    {
        char const *p = a_pInfo ? a_pInfo->GetName().GetText() : nullptr;
        strncpy_s(strInfo, sizeof(strInfo), p ? p : "?", _TRUNCATE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    Log("  IsAvailable exception: code %08lX at %s+0x%IX (access type %Iu, address %08IX), info '%s'", uCode, strModule,
        uOffset, uInfo0, uInfo1, strInfo);
    return EXCEPTION_EXECUTE_HANDLER;
}

GEInt SafeIsAvailableImpl(gCInfo_PS const *a_pInfo)
{
    __try
    {
        return a_pInfo->IsAvailable() ? 1 : 0;
    }
    __except (AvailExceptionFilter(GetExceptionInformation(), a_pInfo))
    {
        // only a new broken info counts toward the burst gate; the broken one is not asked again
        if (qml::MarkBadInfo(g_BadInfos, reinterpret_cast<unsigned long>(a_pInfo)))
            NoteAvailException();
        return -1;
    }
}

GEInt SafeIsAvailable(gCInfo_PS const *a_pInfo)
{
    if (g_bAvailBroken || qml::IsBadInfo(g_BadInfos, reinterpret_cast<unsigned long>(a_pInfo)))
        return -1;
    LARGE_INTEGER t0, t1;
    ::QueryPerformanceCounter(&t0);
    GEInt r = SafeIsAvailableImpl(a_pInfo);
    ::QueryPerformanceCounter(&t1);
    ++g_uAvailCalls;
    g_llAvailTicks += t1.QuadPart - t0.QuadPart;
    return r;
}

struct SPos
{
    GEBool bFound;
    GEBool bDead;
    GEFloat fX, fY, fZ;
    GEBool bNpc;       // 1.10.0: talks / turn-ins can belong to things (HolyFire_Tester: the holy fire for the cups)
    GEBool bEnabled;   // 1.11.1: switched-off NPCs get no entry (qml::OwnerShown)
    eCEntity *pEntity; // valid during Collect only
};

// not an NPC: gCInfo_PS::GetEntity finds NPCs only; any scene entity of that exact name (1.10.0: the holy fire)
void SceneEntityImpl(bCString const *a_pName, eCEntity **a_ppOut)
{
    eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
    if (!pScene)
        return;
    bTPtrArray<eCEntity *> arr;
    pScene->GetEntitiesByName(*a_pName, arr);
    for (GEInt i = 0; i < arr.GetCount(); ++i)
        if (arr[i] && (!*a_ppOut || arr[i]->IsEnabled()))
            *a_ppOut = arr[i];
}

// 1.13.36: living, switched-on NPCs (creatures) with this name - Hanson's 11 deer all are "Hanson_Deer"
struct SLiving
{
    GEFloat fX, fY, fZ;
};
void LivingByNameImpl(bCString const *a_pName, std::vector<SLiving> *a_pOut)
{
    eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
    if (!pScene)
        return;
    bTPtrArray<eCEntity *> arr;
    pScene->GetEntitiesByName(*a_pName, arr);
    for (GEInt i = 0; i < arr.GetCount(); ++i)
    {
        eCEntity *p = arr[i];
        if (!p || !p->IsEnabled() || !p->HasPropertySet(eEPropertySetType_NPC) || gCEntity::IsDead(p))
            continue;
        bCVector const &Pos = p->GetWorldPosition();
        a_pOut->push_back({Pos.GetX(), Pos.GetY(), Pos.GetZ()});
    }
}
void SafeLivingByName(bCString const *a_pName, std::vector<SLiving> *a_pOut)
{
    __try
    {
        LivingByNameImpl(a_pName, a_pOut);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("living by name");
    }
}

GEBool SafeSceneEntity(bCString const *a_pName, eCEntity **a_ppOut)
{
    __try
    {
        SceneEntityImpl(a_pName, a_ppOut);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("scene entity by name");
        return GEFalse;
    }
}

void SafeEntityPos(gCInfo_PS const *a_pAnyInfo, bCString const *a_pName, SPos *a_pOut)
{
    a_pOut->bFound = GEFalse;
    a_pOut->bDead = GEFalse;
    a_pOut->bNpc = GETrue;
    a_pOut->pEntity = nullptr;
    __try
    {
        eCEntity *pEntity = gCInfo_PS::GetEntity(*a_pName);
        if (!pEntity)
        {
            SafeSceneEntity(a_pName, &pEntity);
            if (!pEntity)
                return;
            a_pOut->bNpc = GEFalse;
            static int s_iThingLogs = 0;
            if (s_iThingLogs++ < 20)
                Log("  thing: %s is not an NPC - found in the scene, enabled %d", a_pName->GetText(),
                    pEntity->IsEnabled() ? 1 : 0);
        }
        else
            a_pOut->bNpc = pEntity->HasPropertySet(eEPropertySetType_NPC);
        a_pOut->pEntity = pEntity;
        a_pOut->bEnabled = pEntity->IsEnabled();
        bCVector const &Pos = pEntity->GetWorldPosition();
        a_pOut->fX = Pos.GetX();
        a_pOut->fY = Pos.GetY();
        a_pOut->fZ = Pos.GetZ();
        a_pOut->bDead = a_pOut->bNpc && a_pAnyInfo->IsDead(pEntity);
        // NPCs that left the story are parked far outside the world
        GEFloat dx = Pos.GetX() + 220000.0f, dy = Pos.GetY() - 100000.0f, dz = Pos.GetZ() - 100000.0f;
        a_pOut->bFound = dx * dx + dy * dy + dz * dz > 2000.0f * 2000.0f;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("GetEntity / entity read");
    }
}

// Targets of a quest: DeliveryEntities (whom to kill / defeat / find ...) and DestinationEntity (where to bring
// someone). Names are copied as pointers into the quest's own strings, valid during Collect.
int const MAX_TARGETS = 16;
struct STargets
{
    int iType;
    int iCount;
    char const *arrNames[MAX_TARGETS];
    GEU32 arrAmount[MAX_TARGETS];
    GEI32 arrCounter[MAX_TARGETS];
    char const *strDestination;
};

GEBool SafeQuestTargets(gCQuest_PS *a_pQuest, STargets *a_pOut)
{
    a_pOut->iCount = 0;
    a_pOut->strDestination = nullptr;
    __try
    {
        a_pOut->iType = static_cast<int>(static_cast<gEQuestType>(a_pQuest->GetType()));
        bTObjArray<bCString> &arrNames = a_pQuest->AccessDeliveryEntities();
        bTValArray<GEU32> &arrAmounts = a_pQuest->AccessDeliveryAmounts();
        bTValArray<GEI32> &arrCounter = a_pQuest->AccessDeliveryCounter();
        for (GEInt i = 0; i < arrNames.GetCount() && a_pOut->iCount < MAX_TARGETS; ++i)
        {
            char const *s = arrNames[i].GetText();
            if (!s || !*s)
                continue;
            a_pOut->arrNames[a_pOut->iCount] = s;
            a_pOut->arrAmount[a_pOut->iCount] = i < arrAmounts.GetCount() ? arrAmounts[i] : 0;
            a_pOut->arrCounter[a_pOut->iCount] = i < arrCounter.GetCount() ? arrCounter[i] : 0;
            ++a_pOut->iCount;
        }
        char const *d = a_pQuest->GetDestinationEntity().GetText();
        if (d && *d)
            a_pOut->strDestination = d;
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("quest targets");
        return GEFalse;
    }
}

// The talk's script (gCInfo_PS::InfoScript, property object at +0x100, Game.dll GetInfoScript) is a list of
// commands (Say, Give, GiveXP, RunQuest, CloseQuest, ...). Only CloseQuest <quest> turns the quest in; a Delivery
// talk without it is a step (1.5.1: Redge "Nomads and bandits": pay -> then find Sinikar).
// Returns 1 = closes this quest, 0 = does not, -1 = no script / unreadable. a_strCmds gets a short command list.
int SafeScriptClosesQuest(gCInfo_PS *a_pInfo, char const *a_strQuest, char *a_strCmds, size_t a_uCmds)
{
    a_strCmds[0] = 0;
    __try
    {
        // as gCInfo_PS::Execute does: the property object's virtual GetObject() (vtable slot 0)
        bCPropertyObjectBase const *pProp =
            reinterpret_cast<bCPropertyObjectBase const *>(reinterpret_cast<char const *>(a_pInfo) + 0x100);
        gCInfoScript_PS *pScript = static_cast<gCInfoScript_PS *>(pProp->GetObject());
        if (!pScript)
            return -1;
        int iResult = 0;
        size_t uLen = 0;
        for (GEInt i = 0, n = pScript->GetCommandCount(); i < n; ++i)
        {
            gCInfoScriptLine_PS const *pLine = pScript->GetCommand(i);
            if (!pLine)
                continue;
            char const *strCmd = pLine->GetCommand().GetText();
            if (!strCmd)
                continue;
            if (lstrcmpiA(strCmd, "Say") && uLen + 40 < a_uCmds)
            {
                char const *strArg = pLine->GetEntity1().GetText();
                char const *strId = pLine->GetID1().GetText();
                // 1.13.35: AppendF cuts instead of sprintf_s's fastfail (the 40 left was less than one entry)
                uLen = qml::AppendF(a_strCmds, a_uCmds, uLen, " %.40s(%.24s|%.24s)", strCmd, strArg ? strArg : "",
                                    strId ? strId : "");
            }
            if (!lstrcmpiA(strCmd, "CloseQuest"))
                for (char const *s : {pLine->GetEntity1().GetText(), pLine->GetEntity2().GetText(),
                                      pLine->GetID1().GetText(), pLine->GetID2().GetText()})
                    if (s && !lstrcmpiA(s, a_strQuest))
                        iResult = 1;
        }
        return iResult;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("info script");
        return -1;
    }
}

bool ContainsNoCase(char const *a_strText, char const *a_strPart)
{
    for (char const *p = a_strText; *p; ++p)
    {
        char const *a = p, *b = a_strPart;
        while (*a && *b && std::tolower(static_cast<unsigned char>(*a)) == std::tolower(static_cast<unsigned char>(*b)))
            ++a, ++b;
        if (!*b)
            return true;
    }
    return false;
}

// 1.13.38: what a talk's script gives / takes, read once per session (qml::SScriptFacts) - reading all ~6000
// scripts in every collection cost 50-70 ms (1.13.37 profile)
std::unordered_map<gCInfo_PS const *, qml::SScriptFacts> g_mapFacts;
std::unordered_map<std::string, std::vector<gCInfo_PS *>> g_mapNpcGivesIdx; // item (lower) -> talks, list order
qml::SListSig g_FactsSig = {-1, nullptr, nullptr};

void ScriptFactsImpl(gCInfo_PS *a_pInfo, qml::SScriptFacts *a_pOut)
{
    bCPropertyObjectBase const *pProp =
        reinterpret_cast<bCPropertyObjectBase const *>(reinterpret_cast<char const *>(a_pInfo) + 0x100);
    gCInfoScript_PS *pScript = static_cast<gCInfoScript_PS *>(pProp->GetObject());
    if (!pScript)
        return;
    for (GEInt i = 0, c = pScript->GetCommandCount(); i < c; ++i)
    {
        gCInfoScriptLine_PS const *pLine = pScript->GetCommand(i);
        if (pLine)
            qml::AddScriptLine(*a_pOut, pLine->GetCommand().GetText(), pLine->GetEntity1().GetText(),
                               pLine->GetEntity2().GetText(), pLine->GetID1().GetText());
    }
}

GEBool SafeScriptFacts(gCInfo_PS *a_pInfo, qml::SScriptFacts *a_pOut)
{
    __try
    {
        ScriptFactsImpl(a_pInfo, a_pOut);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("info script (facts)");
        return GEFalse;
    }
}

qml::SScriptFacts const &Facts(gCInfo_PS *a_pInfo)
{
    auto it = g_mapFacts.find(a_pInfo);
    if (it == g_mapFacts.end())
    {
        qml::SScriptFacts F;
        SafeScriptFacts(a_pInfo, &F);
        it = g_mapFacts.emplace(a_pInfo, std::move(F)).first;
    }
    return it->second;
}

// at the start of a collection: read all scripts once; again only when the talk list is another (a save loaded)
void PrepareFacts(bTPtrArray<gCInfo_PS *> &a_arrInfos)
{
    GEInt n = a_arrInfos.GetCount();
    qml::SListSig Sig = {n, n > 0 ? a_arrInfos[0] : nullptr, n > 0 ? a_arrInfos[n - 1] : nullptr};
    if (!qml::NewTalkList(Sig, g_FactsSig, g_BadInfos, g_AvailGate)) // 1.13.57: also forgets the old broken talks
        return;
    LARGE_INTEGER t0, t1, f;
    ::QueryPerformanceCounter(&t0);
    g_FactsSig.iCount = -1; // valid only when the whole list was read (below)
    g_mapFacts.clear();
    g_mapNpcGivesIdx.clear();
    int iGives = 0;
    for (GEInt i = 0; i < n; ++i)
    {
        gCInfo_PS *p = a_arrInfos[i];
        if (!p)
            continue;
        qml::SScriptFacts const &F = Facts(p);
        for (std::string const &strItem : F.arrNpcGives)
        {
            std::vector<gCInfo_PS *> &arr = g_mapNpcGivesIdx[strItem];
            if (arr.empty() || arr.back() != p)
                arr.push_back(p), ++iGives;
        }
    }
    g_FactsSig = Sig;
    ::QueryPerformanceCounter(&t1);
    ::QueryPerformanceFrequency(&f);
    Log("script facts: %d talks read in %.1f ms (%d hand-outs of %u items) - kept until another talk list",
        static_cast<int>(n), 1000.0 * (t1.QuadPart - t0.QuadPart) / f.QuadPart, iGives,
        static_cast<unsigned>(g_mapNpcGivesIdx.size()));
}

int SafeCondItems(gCInfo_PS *a_pInfo, char a_arr[4][96]);

// 1.13.48: game events the player knows (gCPlayerMemory_PS::PlayerKnows, set by SetGameEvent), lower case
void PlayerKnowsImpl(std::vector<std::string> *a_pOut)
{
    eCEntity *pPlayer = gCInfo_PS::GetPlayer();
    if (!pPlayer)
        return;
    gCPlayerMemory_PS const *pMem =
        static_cast<gCPlayerMemory_PS const *>(pPlayer->GetPropertySet(eEPropertySetType_PlayerMemory));
    if (!pMem)
        return;
    bTObjArray<bCString> const &arr = pMem->GetPlayerKnows();
    for (GEInt i = 0; i < arr.GetCount(); ++i)
        if (arr[i].GetText())
            a_pOut->push_back(Lower(arr[i].GetText()));
}

GEBool SafePlayerKnowsList(std::vector<std::string> *a_pOut)
{
    __try
    {
        PlayerKnowsImpl(a_pOut);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("player memory");
        return GEFalse;
    }
}

// 1.13.48: nothing but CondPlayerKnows / KnowsNot can block the talk (no items, reputation, skill, party, place)
int SafeTalkOnlyKnows(gCInfo_PS *a_pInfo)
{
    __try
    {
        char const *strNear = a_pInfo->GetConditionOwnerNearEntity().GetText();
        return a_pInfo->GetCondItems().GetCount() == 0 && a_pInfo->GetCondSecondaryNPC().GetCount() == 0 &&
               a_pInfo->GetCondWearsItem().GetCount() == 0 && a_pInfo->GetCondHasSkill().GetCount() == 0 &&
               a_pInfo->GetCondReputGroup().GetCount() == 0 && a_pInfo->GetCondPAL().GetCount() == 0 &&
               a_pInfo->GetCondPlayerPartyMember().GetCount() == 0 && (!strNear || !*strNear);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("talk conditions");
        return 0;
    }
}

// the names in CondPlayerKnows (or KnowsNot), lower case
void KnowsListImpl(gCInfo_PS *a_pInfo, bool a_bNot, std::vector<std::string> *a_pOut)
{
    bTObjArray<bCString> const &arr =
        a_bNot ? a_pInfo->GetConditionPlayerKnowsNot() : a_pInfo->GetConditionPlayerKnows();
    for (GEInt k = 0; k < arr.GetCount(); ++k)
        if (arr[k].GetText() && *arr[k].GetText())
            a_pOut->push_back(Lower(arr[k].GetText()));
}

GEBool SafeKnowsList(gCInfo_PS *a_pInfo, bool a_bNot, std::vector<std::string> *a_pOut)
{
    __try
    {
        KnowsListImpl(a_pInfo, a_bNot, a_pOut);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("talk knows");
        return GEFalse;
    }
}

// 1.13.39: does one of this NPC's talks hand the item to the player (not had yet, or repeatable)? 0 no, 1 one is
// available now, 2 only closed ones (*a_ppInfo = one of them, for the log)
int NpcTalkGives(std::string const &a_strItemLower, std::string const &a_strOwnerLower, gCInfo_PS **a_ppInfo)
{
    *a_ppInfo = nullptr;
    auto it = g_mapNpcGivesIdx.find(a_strItemLower);
    if (it == g_mapNpcGivesIdx.end())
        return 0;
    int r = 0;
    for (gCInfo_PS *p : it->second)
        if (p && (!p->GetInfoGiven() || p->GetPermanent()) && Lower(p->GetOwner().GetText()) == a_strOwnerLower)
        {
            char arrCond[4][96];
            int iCond = SafeCondItems(p, arrCond);
            std::vector<std::string> arrCondLower;
            for (int k = 0; k < iCond && k < 4; ++k)
                arrCondLower.push_back(Lower(arrCond[k]));
            if (qml::TalkNeedsItem(arrCondLower, a_strItemLower))
                continue; // 1.13.42: the player brings it here
            *a_ppInfo = p;
            if (SafeIsAvailable(p) == 1)
                return 1;
            r = 2;
        }
    return r;
}

// 1.10.0: the first item the player hands over in a talk's script (Give(player|npc|item|n)) and the XP it gives
GEBool SafeGivenItem(gCInfo_PS *a_pInfo, char *a_strItem, size_t a_uItem, int *a_pXP)
{
    qml::SScriptFacts const &F = Facts(a_pInfo);
    lstrcpynA(a_strItem, F.strPlayerGives.c_str(), static_cast<int>(a_uItem));
    *a_pXP = F.iXP;
    return a_strItem[0] != 0;
}

// 1.13.23: the first AddQuestLog in a talk's script that names another quest (a nameless sub-quest's talks write to
// the journal of the quest they belong to: Brant_BringNpc_Worker_01 -> Brant_Report_Workers)
GEBool SafeQuestLogOf(gCInfo_PS *a_pInfo, char const *a_strOwnQuest, char *a_strOut, size_t a_uOut)
{
    a_strOut[0] = 0;
    __try
    {
        bCPropertyObjectBase const *pProp =
            reinterpret_cast<bCPropertyObjectBase const *>(reinterpret_cast<char const *>(a_pInfo) + 0x100);
        gCInfoScript_PS *pScript = static_cast<gCInfoScript_PS *>(pProp->GetObject());
        if (!pScript)
            return GEFalse;
        for (GEInt i = 0, c = pScript->GetCommandCount(); i < c; ++i)
        {
            gCInfoScriptLine_PS const *pLine = pScript->GetCommand(i);
            if (!pLine || !pLine->GetCommand().GetText() || lstrcmpiA(pLine->GetCommand().GetText(), "AddQuestLog"))
                continue;
            char const *strQ = pLine->GetID1().GetText();
            if (strQ && *strQ && lstrcmpiA(strQ, a_strOwnQuest))
            {
                lstrcpynA(a_strOut, strQ, static_cast<int>(a_uOut));
                return GETrue;
            }
        }
        return GEFalse;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("info script (quest log)");
        return GEFalse;
    }
}

// 1.13.24: services the engine adds to the dialog by itself: trade, teach, join (gCDialog_PS)
void SafeDialogServices(eCEntity *a_pEntity, bool *a_pTrade, bool *a_pTeach, bool *a_pParty)
{
    *a_pTrade = *a_pTeach = *a_pParty = false;
    __try
    {
        if (!a_pEntity)
            return;
        gCDialog_PS *pDlg = static_cast<gCDialog_PS *>(a_pEntity->GetPropertySet(eEPropertySetType_Dialog));
        if (!pDlg)
            return;
        *a_pTrade = pDlg->AccessTradeEnabled() != GEFalse;
        *a_pTeach = pDlg->AccessTeachEnabled() != GEFalse;
        *a_pParty = pDlg->AccessPartyEnabled() != GEFalse;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("dialog services");
    }
}

// 1.10.0: does the player carry the item? (giving talks: the talk's own conditions are not always an item check -
// Ketil's fur barter showed for 6 furs). -1 = unknown.
// 1.13.30: the items a talk needs (CondItems), up to 4
int SafeCondItems(gCInfo_PS *a_pInfo, char a_arr[4][96])
{
    __try
    {
        bTObjArray<bCString> const &arr = a_pInfo->GetCondItems();
        int n = 0;
        for (GEInt k = 0; k < arr.GetCount() && n < 4; ++k)
        {
            char const *str = arr[k].GetText();
            if (str && *str)
                strncpy_s(a_arr[n++], 96, str, _TRUNCATE);
        }
        return n;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("cond items");
        return 0;
    }
}

// 1.13.47: the secondary NPCs a talk names (CondSecondaryNPC), up to 4
int SafeCondNpcs(gCInfo_PS *a_pInfo, char a_arr[4][96])
{
    __try
    {
        bTObjArray<bCString> const &arr = a_pInfo->GetCondSecondaryNPC();
        int n = 0;
        for (GEInt k = 0; k < arr.GetCount() && n < 4; ++k)
        {
            char const *str = arr[k].GetText();
            if (str && *str)
                strncpy_s(a_arr[n++], 96, str, _TRUNCATE);
        }
        return n;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("cond npcs");
        return 0;
    }
}

// 1.13.32: how many of an item the talk takes from the player: ID2 of its Give(player|npc|item) line, else 1
int SafeGiveAmount(gCInfo_PS *a_pInfo, char const *a_strItem)
{
    __try
    {
        bCPropertyObjectBase const *pProp =
            reinterpret_cast<bCPropertyObjectBase const *>(reinterpret_cast<char const *>(a_pInfo) + 0x100);
        gCInfoScript_PS *pScript = static_cast<gCInfoScript_PS *>(pProp->GetObject());
        if (!pScript)
            return 1;
        for (GEInt i = 0, c = pScript->GetCommandCount(); i < c; ++i)
        {
            gCInfoScriptLine_PS const *pLine = pScript->GetCommand(i);
            if (!pLine || !pLine->GetCommand().GetText() || lstrcmpiA(pLine->GetCommand().GetText(), "Give"))
                continue;
            char const *strId = pLine->GetID1().GetText();
            if (!strId || lstrcmpiA(strId, a_strItem) ||
                !qml::PlayerGivesItem(pLine->GetEntity1().GetText(), pLine->GetEntity2().GetText(), strId))
                continue;
            char const *strN = pLine->GetID2().GetText();
            int n = strN ? std::atoi(strN) : 0;
            return n > 0 ? n : 1;
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("info script (give amount)");
        return 1;
    }
}

// 1.13.32: how many of an item the player carries (-1 = unknown)
int SafePlayerCount(char const *a_strTemplate)
{
    __try
    {
        eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
        eCEntity *pPlayer = gCInfo_PS::GetPlayer();
        if (!pScene || !pPlayer)
            return -1;
        eCTemplateEntity *pTemplate = pScene->GetTemplateEntityByName(bCString(a_strTemplate));
        if (!pTemplate)
            return -1;
        gCInventory_PS const *pInv =
            static_cast<gCInventory_PS const *>(pPlayer->GetPropertySet(eEPropertySetType_Inventory));
        if (!pInv)
            return -1;
        GEInt i = pInv->FindStackIndex(pTemplate);
        if (i < 0)
            return 0;
        gCInventoryStack const *pStack = pInv->GetStack(i);
        return pStack ? pStack->GetAmount() : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("player item count");
        return -1;
    }
}

// 1.13.30: the player's inventory in one number (stacks and amounts): it changes when an item is picked up or looted
long long SafePlayerInvSig()
{
    __try
    {
        eCEntity *pPlayer = gCInfo_PS::GetPlayer();
        if (!pPlayer)
            return -1;
        gCInventory_PS const *pInv =
            static_cast<gCInventory_PS const *>(pPlayer->GetPropertySet(eEPropertySetType_Inventory));
        if (!pInv)
            return -1;
        long long sig = pInv->GetStackCount();
        for (GEInt i = 0; i < pInv->GetStackCount(); ++i)
        {
            gCInventoryStack const *pStack = pInv->GetStack(i);
            if (pStack)
                sig = sig * 31 + pStack->GetAmount() + 7 * i;
        }
        return sig;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

int SafePlayerHas(char const *a_strTemplate)
{
    __try
    {
        eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
        eCEntity *pPlayer = gCInfo_PS::GetPlayer();
        if (!pScene || !pPlayer)
            return -1;
        eCTemplateEntity *pTemplate = pScene->GetTemplateEntityByName(bCString(a_strTemplate));
        if (!pTemplate)
            return -1;
        gCInventory_PS const *pInv =
            static_cast<gCInventory_PS const *>(pPlayer->GetPropertySet(eEPropertySetType_Inventory));
        if (!pInv)
            return -1;
        return pInv->FindStackIndex(pTemplate) >= 0 ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("player has item");
        return -1;
    }
}

// diagnostics (1.10.0): talks whose script mentions an item - how "give the blessed cup to a knight" is written
void SafeLogItemTalk(gCInfo_PS *a_pInfo, char const *a_strPart)
{
    __try
    {
        bCPropertyObjectBase const *pProp =
            reinterpret_cast<bCPropertyObjectBase const *>(reinterpret_cast<char const *>(a_pInfo) + 0x100);
        gCInfoScript_PS *pScript = static_cast<gCInfoScript_PS *>(pProp->GetObject());
        if (!pScript)
            return;
        bool bHit = false;
        char buf[700];
        buf[0] = 0;
        size_t n = 0;
        for (GEInt i = 0, c = pScript->GetCommandCount(); i < c && n < 600; ++i)
        {
            gCInfoScriptLine_PS const *pLine = pScript->GetCommand(i);
            if (!pLine)
                continue;
            char const *f[5] = {pLine->GetCommand().GetText(), pLine->GetEntity1().GetText(),
                                pLine->GetEntity2().GetText(), pLine->GetID1().GetText(), pLine->GetID2().GetText()};
            for (int k = 1; k < 5; ++k)
                if (f[k] && ContainsNoCase(f[k], a_strPart))
                    bHit = true;
            if (f[0] && lstrcmpiA(f[0], "Say"))
                n = qml::AppendF(buf, sizeof(buf), n, " %s(%s|%s|%s|%s)", f[0], f[1] ? f[1] : "", f[2] ? f[2] : "",
                                 f[3] ? f[3] : "", f[4] ? f[4] : "");
        }
        if (!bHit)
            return;
        char const *strQuest = a_pInfo->GetQuest().GetText();
        Log("  item talk: %s owner %s quest '%s' type %d cond %d given %d perm %d avail %d:%s", a_pInfo->GetName().GetText(),
            a_pInfo->GetOwner().GetText(), strQuest ? strQuest : "",
            static_cast<int>(static_cast<gEInfoType>(a_pInfo->GetType())),
            static_cast<int>(static_cast<gEInfoCondType>(a_pInfo->GetConditionType())), a_pInfo->GetInfoGiven() ? 1 : 0,
            a_pInfo->GetPermanent() ? 1 : 0, SafeIsAvailable(a_pInfo), buf);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("item talk log");
    }
}

// diagnostics: why a turn-in counts as available (1.3.0 report: "defeat Angar" green after the win)
void LogReadyInfo(gCQuest_PS *a_pQuest, gCInfo_PS *a_pInfo, int a_iStatus)
{
    __try
    {
        char const *strNear = a_pInfo->GetConditionOwnerNearEntity().GetText();
        char const *strParent = a_pInfo->GetParent().GetText();
        Log("  info: quest %s (status %d, type %d) info %s parent '%s' owner %s cond %d given %d perm %d near '%s' "
            "party %d knows %d",
            a_pQuest ? a_pQuest->GetName().GetText() : "-", a_iStatus,
            a_pQuest ? static_cast<int>(static_cast<gEQuestType>(a_pQuest->GetType())) : -1, // 1.13.39: no quest
            a_pInfo->GetName().GetText(), strParent ? strParent : "", a_pInfo->GetOwner().GetText(),
            static_cast<int>(static_cast<gEInfoCondType>(a_pInfo->GetConditionType())), a_pInfo->GetInfoGiven() ? 1 : 0,
            a_pInfo->GetPermanent() ? 1 : 0, strNear ? strNear : "", a_pInfo->GetCondPlayerPartyMember().GetCount(),
            a_pInfo->GetConditionPlayerKnows().GetCount());
        // the other conditions (1.6.7: Asam "Ishtar access" green although the reputation is too low)
        char buf[600];
        size_t n = qml::AppendF(buf, sizeof(buf), 0, "    conds: type %d gold %d",
                                static_cast<int>(static_cast<gEInfoType>(a_pInfo->GetType())), a_pInfo->GetGoldCost());
        auto Add = [&](char const *a_strWhat, bTObjArray<bCString> const &a_arr) {
            for (GEInt k = 0; k < a_arr.GetCount() && n < 520; ++k)
                n = qml::AppendF(buf, sizeof(buf), n, " %s=%s", a_strWhat, a_arr[k].GetText() ? a_arr[k].GetText() : "");
        };
        Add("reput", a_pInfo->GetCondReputGroup());
        Add("relation", a_pInfo->GetCondReputRelation());
        Add("item", a_pInfo->GetCondItems());
        Add("pal", a_pInfo->GetCondPAL());
        Add("skill", a_pInfo->GetCondHasSkill());
        Add("wears", a_pInfo->GetCondWearsItem());
        Add("knows", a_pInfo->GetConditionPlayerKnows());
        Add("knowsnot", a_pInfo->GetConditionPlayerKnowsNot());
        Add("npc", a_pInfo->GetCondSecondaryNPC());
        bTObjArray<GEU32> const &arrAmount = a_pInfo->GetCondReputAmount();
        for (GEInt k = 0; k < arrAmount.GetCount() && n < 560; ++k)
            n = qml::AppendF(buf, sizeof(buf), n, " amount=%u", arrAmount[k]);
        Log("%s", buf);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("ready info log");
    }
}

GEBool SafePlayerPos(GEFloat *a_pX, GEFloat *a_pZ)
{
    __try
    {
        eCEntity *pPlayer = gCInfo_PS::GetPlayer();
        if (!pPlayer)
            return GEFalse;
        bCVector const &Pos = pPlayer->GetWorldPosition();
        *a_pX = Pos.GetX();
        *a_pZ = Pos.GetZ();
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("GetPlayer");
        return GEFalse;
    }
}

std::wstring LocString(char const *a_strId)
{
    eCLocString Loc{bCString(a_strId)};
    bCUnicodeString Text = Loc.GetString();
    GELPCUnicodeChar p = Text;
    return std::wstring(p ? p : L"");
}

// Region of a quest folder ("Myrtana/Silden_City/") in Russian; unknown names are shown as they are.
std::wstring RegionName(char const *a_strFolder, std::string &a_strKey)
{
    std::string f(a_strFolder ? a_strFolder : "");
    std::vector<std::string> parts;
    size_t start = 0;
    for (size_t i = 0; i <= f.size(); ++i)
        if (i == f.size() || f[i] == '/' || f[i] == '\\')
        {
            if (i > start)
                parts.push_back(f.substr(start, i - start));
            start = i + 1;
        }
    std::string key = parts.size() >= 2 ? parts[1] : (parts.empty() ? "World" : parts[0]);
    for (char const *suffix : {"_City", "_Outdoor", "_Camp"})
    {
        size_t n = std::strlen(suffix);
        if (key.size() > n && key.compare(key.size() - n, n, suffix) == 0)
            key.resize(key.size() - n);
    }
    if (parts.size() >= 2 && (parts[0] == "World" || parts[0] == "Hauptstory"))
        key = parts[0];
    a_strKey = Lower(key.c_str());
    static std::map<std::string, wchar_t const *> const s_Names = {
        {"ardea", L"Ардея"},         {"silden", L"Сильден"},     {"montera", L"Монтера"},
        {"geldern", L"Гельдерн"},    {"trelis", L"Трелис"},      {"kapdun", L"Кап Дун"},
        {"faring", L"Фаринг"},       {"okara", L"Окара"},        {"nemora", L"Немора"},
        {"reddock", L"Реддок"},      {"vangard", L"Венгард"},    {"gotha", L"Гота"},
        {"morasul", L"Мора Сул"},    {"bakaresh", L"Бакареш"},   {"braga", L"Брага"},
        {"kdw", L"Маги воды"},       {"bensala", L"Бен Сала"},   {"ishtar", L"Ишхтар"},
        {"benerai", L"Бен Эрай"},    {"lago", L"Лаго"},          {"varant", L"Варант"},
        {"hammerclan", L"Клан Молота"}, {"wolfclan", L"Клан Волка"}, {"fireclan", L"Клан Огня"},
        {"innos_monastery", L"Монастырь Инноса"}, {"hauptstory", L"Основной сюжет"}, {"world", L"Разное"},
        {"pc_hero", L"Разное"},      {"myrtana", L"Миртана"},    {"nordmar", L"Нордмар"}};
    auto it = s_Names.find(a_strKey);
    if (it != s_Names.end())
        return it->second;
    return Widen(key.c_str());
}

struct SEntry
{
    int iKind;
    std::string strQuestKey; // lower-case quest name: all entries of one quest (giver, turn-in, targets)
    std::string strSubQuestKey; // 1.13.52: own quest key of an entry moved into its umbrella quest, else empty
    std::wstring strQuest;
    std::wstring strNpc;
    std::string strNpcId;
    std::wstring strRegion;
    std::string strRegionKey;
    GEU32 uXP;
    GEFloat fX, fY, fZ;
    std::string strEntity; // the owner's name as the game knows it (GetEntity)
    std::wstring strAction; // what to do: "убить Кнут" (1.9.0)
    int iTgt = qml::ETI_Generic; // targets: icon of what to do (1.12.0)
    bool bDone = false; // 1.13.15: a talk of a running quest already chosen - grey, only for the quest in focus
    bool bLater = false; // 1.13.25: a target that cannot be done yet (no talk now) - grey, shown as usual
    int iType = qml::ETI_Generic; // 1.13.31: legend type rows (qml::EntryType) - every entry, not only targets
};

struct SNpcMarker // one marker per NPC; it lists every entry of that NPC
{
    std::string strNpcId;
    std::string strEntity;
    GEFloat fX, fY, fZ; // world markers update these from the live entity
    GEBool bDisabled = GEFalse; // entity switched off (not yet in the story, 1.9.1: "talk to the farmer" in a cave)
    GEBool bDead = GEFalse;     // 1.13.30: world refresh - a killed target is not drawn
    int iKind; // best kind: Ready < Blocked < Running < Take
    std::vector<int> arrEntries;
};

std::vector<SEntry> g_arrEntries;
void UpdateQueryQuests(); // search (1.10.0): after every collection, the entries changed
GEBool g_bRightWasDown = GETrue; // right button held (edge detection)
GEBool g_bHoverLineBtn = GEFalse; // mouse over the hide / restore button of the hovered list line (1.13.0)
std::set<std::string> g_setFocus; // quests shown alone (click on a marker / list line); empty = all
std::wstring g_strFocusTitle;
int g_iTgtOnly = -1; // legend click (1.12.1): only the targets of this group (qml::ETargetIcon), -1 = off
int g_iKindOnly = -1; // legend click on a layer's name (1.13.36): only this layer (EKind_*), -1 = off
int g_iKindBoxR = 0;  // right edge of a layer row's icon + checkbox (set when drawn)
std::string g_strPinned; // one marker of the focus followed in the world (a list line was clicked), "" = all
// hidden quests (1.13.0): quest key -> name (UTF-8, only for people reading the file); never on map, list, world
std::map<std::string, std::string> g_mapHidden;
GEBool g_bShowHidden = GEFalse; // legend row: the list / map show only the hidden quests (to bring one back)
char g_strHiddenPath[MAX_PATH] = "";

void LoadHidden()
{
    g_mapHidden.clear();
    if (!::GetFullPathNameA("Ini\\QuestMarkers.hidden.txt", MAX_PATH, g_strHiddenPath, nullptr))
    {
        g_strHiddenPath[0] = 0;
        return;
    }
    FILE *f = nullptr;
    if (fopen_s(&f, g_strHiddenPath, "rb") || !f)
    {
        Log("hidden quests: %s not found - none hidden", g_strHiddenPath);
        return;
    }
    char line[1024];
    while (std::fgets(line, sizeof(line), f))
    {
        std::string k = qml::HiddenKeyOfLine(line);
        if (k.empty())
            continue;
        char const *t = std::strchr(line, '\t');
        std::string strName;
        if (t)
        {
            strName = t + 1;
            while (!strName.empty() && (strName.back() == '\r' || strName.back() == '\n'))
                strName.pop_back();
        }
        g_mapHidden[k] = strName;
    }
    std::fclose(f);
    Log("hidden quests: %u from %s", static_cast<unsigned>(g_mapHidden.size()), g_strHiddenPath);
}

void SaveHidden()
{
    if (!g_strHiddenPath[0])
        return;
    FILE *f = nullptr;
    if (fopen_s(&f, g_strHiddenPath, "wb") || !f)
    {
        Log("hidden quests: cannot write %s", g_strHiddenPath);
        return;
    }
    std::fputs("\xEF\xBB\xBF# QuestMarkers: hidden quests. One per line: quest key <TAB> name. "
               "Delete a line (or click the button in the list) to show the quest again.\r\n",
               f);
    for (auto const &kv : g_mapHidden)
        std::fprintf(f, "%s\t%s\r\n", kv.first.c_str(), kv.second.c_str());
    std::fclose(f);
}

GEBool IsHidden(std::string const &a_strQuestKey)
{
    return g_mapHidden.count(a_strQuestKey) != 0;
}

GEBool Shown(SEntry const &a_Entry);
std::vector<SNpcMarker> g_arrMarkers;
int g_arrKindCount[EKind_Count] = {};
int g_arrTgtCount[qml::ETI_Count] = {}; // targets by icon (1.12.0), all quests (log)
int g_arrShownKind[EKind_Count] = {};     // legend counters of the current view (1.13.3: hidden quests left out)
int g_arrShownTgt[qml::ETI_Count] = {};
GEFloat g_fPlayerX = 0, g_fPlayerZ = 0;
GEBool g_bPlayerPos = GEFalse;

// --- quest items lying in the world (1.9.0) ------------------------------------------------------------------------
// HasItems quests name item templates (DeliveryEntities=It_Temmy_Fishpacks). Items lying in the world are entities
// named after their template: eCSceneAdmin::GetEntitiesByName finds them, enabled + pickable = still lying there.
// Read at runtime, so items of other mods' quests work too. The nearest MAX_ITEMS per item get a marker each.

int const MAX_ITEMS = 15;
struct SItemHit
{
    GEFloat fX, fY, fZ;
    eCEntity *pEntity; // valid during Collect only
};

void ItemsByNameImpl(bCString const *a_pName, std::vector<SItemHit> *a_pOut, int *a_pAll)
{
    eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
    if (!pScene)
        return;
    bTPtrArray<eCEntity *> arr;
    pScene->GetEntitiesByName(*a_pName, arr);
    *a_pAll = arr.GetCount();
    for (GEInt i = 0; i < arr.GetCount(); ++i)
    {
        eCEntity *pEntity = arr[i];
        if (!pEntity || !pEntity->IsEnabled() || !pEntity->IsPickable())
            continue;
        bCVector const &Pos = pEntity->GetWorldPosition();
        a_pOut->push_back({Pos.GetX(), Pos.GetY(), Pos.GetZ(), pEntity});
    }
    // 1.9.0: no fallback by part of the name (GetEntityCountByPartName / GetEntityByPartName): it scans every entity,
    // Collect went from 24 to 614 ms. Its log showed that a missing item (It_FiremageCup 11/12) has no world entity
    // at all - it is in a chest or an inventory, which GetEntitiesByName does not see.
}

GEBool SafeItemsByName(bCString const *a_pName, std::vector<SItemHit> *a_pOut, int *a_pAll)
{
    __try
    {
        ItemsByNameImpl(a_pName, a_pOut, a_pAll);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("scene items");
        return GEFalse;
    }
}

void FocusNameImpl(eCEntity *a_pEntity, std::wstring *a_pOut)
{
    Entity E(a_pEntity);
    bCUnicodeString strName = E.GetFocusName();
    GELPCUnicodeChar p = strName;
    if (p)
        *a_pOut = p;
}

GEBool SafeFocusName(eCEntity *a_pEntity, std::wstring *a_pOut)
{
    __try
    {
        FocusNameImpl(a_pEntity, a_pOut);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("item focus name");
        return GEFalse;
    }
}

// --- quest items in chests and inventories (1.9.1) --------------------------------------------------------------
// An item that does not lie in the world (1.9.0: the last fire-mage cup) is in an inventory: a chest or an NPC.
// The entity graphs of all dynamic contexts are walked once per collection that needs it, the entities with an
// inventory (not the player) are kept for that collection, and FindStackIndex(template) tells who holds the item.
// Runtime data again, so other mods' items and chests count. The walk is done on map opening; in the world (every
// 30 s) the result of the last walk is reused, a new walk at most every 2 minutes.

struct SHeld
{
    GEFloat fX, fY, fZ;
    GEBool bNpc;
    int iStack;             // gEStackType: 0 normal, 1 treasure (plunder), 2 merchandise
    std::wstring strHolder; // focus name: "Каррипто", "Сундук"
    std::string strEntity;  // NPC: name for GetEntity (live position, same marker as its quests)
};
std::map<std::string, std::vector<SHeld>> g_mapHeld; // template (lower case) -> holders, from the last walk
std::vector<eCEntity *> g_arrInvEntities;           // entities with an inventory, valid during one Collect only
GEBool g_bCollectQuiet = GEFalse;
GEBool g_bInvIndexBuilt = GEFalse; // in this Collect
GEBool g_bInvAllowed = GEFalse;    // this Collect may walk the graph
DWORD g_dwInvWalk = 0;
GEBool g_bInvEverWalked = GEFalse;
std::set<std::string> g_setHeldLooked; // templates looked up in this Collect

void InvIndexImpl(std::vector<eCEntity *> *a_pOut, int *a_pNodes)
{
    eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
    if (!pScene)
        return;
    eCEntity *pPlayer = gCInfo_PS::GetPlayer();
    std::vector<eCNode *> arrStack;
    for (GEInt c = 0; c < pScene->GetDynamicEntityContextCount(); ++c)
    {
        eCEntityDynamicContext *pContext = pScene->GetDynamicEntityContext(c);
        if (!pContext)
            continue;
        eCNode *pRoot = pContext->GetGraph();
        if (!pRoot)
            continue;
        // the root is not taken as an entity, its children and below are (eCEntity::GetChildAt returns eCEntity *)
        for (GEInt k = 0; k < pRoot->GetChildrenCount(); ++k)
            if (eCNode *pChild = pRoot->GetChildAt(k))
                arrStack.push_back(pChild);
    }
    while (!arrStack.empty() && *a_pNodes < 2000000)
    {
        eCEntity *pEntity = static_cast<eCEntity *>(arrStack.back());
        arrStack.pop_back();
        ++*a_pNodes;
        for (GEInt k = 0; k < pEntity->GetChildrenCount(); ++k)
            if (eCEntity *pChild = pEntity->GetChildAt(k))
                arrStack.push_back(pChild);
        if (pEntity == pPlayer || !pEntity->HasPropertySet(eEPropertySetType_Inventory))
            continue;
        a_pOut->push_back(pEntity);
    }
}

GEBool SafeInvIndex(std::vector<eCEntity *> *a_pOut, int *a_pNodes)
{
    __try
    {
        InvIndexImpl(a_pOut, a_pNodes);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("inventory walk");
        return GEFalse;
    }
}

void HeldImpl(char const *a_strTemplate, std::vector<SHeld> *a_pOut, int *a_pChecked)
{
    // engine calls only: a script Entity per inventory made it 200 ms for 12000 inventories (1.9.1 log)
    eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
    if (!pScene)
        return;
    eCTemplateEntity *pTemplate = pScene->GetTemplateEntityByName(bCString(a_strTemplate));
    if (!pTemplate)
        return;
    for (eCEntity *pEntity : g_arrInvEntities)
    {
        gCInventory_PS const *pInv =
            static_cast<gCInventory_PS const *>(pEntity->GetPropertySet(eEPropertySetType_Inventory));
        if (!pInv)
            continue;
        GEInt iStack = pInv->FindStackIndex(pTemplate);
        if (iStack < 0)
            continue;
        ++*a_pChecked;
        Entity E(pEntity);
        SHeld h;
        gCInventoryStack const *pStack = pInv->GetStack(iStack);
        h.iStack = pStack ? static_cast<int>(pStack->GetType().GetValue()) : 0;
        bCVector const &Pos = pEntity->GetWorldPosition();
        h.fX = Pos.GetX();
        h.fY = Pos.GetY();
        h.fZ = Pos.GetZ();
        h.bNpc = pEntity->HasPropertySet(eEPropertySetType_NPC);
        bCUnicodeString strName = E.GetFocusName();
        GELPCUnicodeChar pName = strName;
        if (pName)
            h.strHolder = pName;
        h.strEntity = pEntity->GetName().GetText(); // NPC: GetEntity name; others: for the log
        if (h.bNpc && !pEntity->IsEnabled())
            continue; // not in the story yet
        // treasure sets of the engine (Plunder_Zarkos, RandomTrader_Mansur, TS_Trophy_Hyena - 1.9.1 log): inventories
        // without a focus name the loot and the traders' goods are made from, not something to walk to; real
        // chests have a name ("Крепкий сундук")
        if (!h.bNpc && h.strHolder.empty())
            continue;
        a_pOut->push_back(h);
    }
}

GEBool SafeHeld(char const *a_strTemplate, std::vector<SHeld> *a_pOut, int *a_pChecked)
{
    __try
    {
        HeldImpl(a_strTemplate, a_pOut, a_pChecked);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("inventory lookup");
        return GEFalse;
    }
}

// 1.13.17/18: an item that is nowhere (CNQ It_SnowTroll_Bone for Pedar) is made when a dead creature is skinned or
// looted: it lies in a treasure set entity (gCTreasureSet_PS, distribution Trophy = 2 / Plunder = 0), and a creature's
// inventory names its sets in TreasureSet1..5. All from the game data: sets of other mods work the same way.
struct STrophy
{
    GEFloat fX, fY, fZ;
    float fDist; // m, from the player at the walk
    int iDist;   // set distribution
    std::wstring strFocus;
};
std::map<std::string, std::vector<STrophy>> g_mapTrophy; // template (lower case) -> live creatures, last walk
std::set<std::string> g_setTrophyLooked;                 // templates looked up in this Collect
int const MAX_TROPHY = 5;

void TrophySourcesImpl(char const *a_strTemplate, GEFloat a_fPX, GEFloat a_fPZ, std::vector<STrophy> *a_pOut,
                       GEBool a_bLog)
{
    eCSceneAdmin *pScene = FindModule<eCSceneAdmin>();
    if (!pScene)
        return;
    eCTemplateEntity *pTemplate = pScene->GetTemplateEntityByName(bCString(a_strTemplate));
    if (!pTemplate)
        return;
    std::map<std::string, int> mapSets; // set name (lower) -> distribution
    for (eCEntity *pEntity : g_arrInvEntities)
    {
        if (!pEntity->HasPropertySet(eEPropertySetType_TreasureSet))
            continue;
        gCInventory_PS const *pInv =
            static_cast<gCInventory_PS const *>(pEntity->GetPropertySet(eEPropertySetType_Inventory));
        if (!pInv || pInv->FindStackIndex(pTemplate) < 0)
            continue;
        gCTreasureSet_PS *pSet = static_cast<gCTreasureSet_PS *>(pEntity->GetPropertySet(eEPropertySetType_TreasureSet));
        int iDist = pSet ? static_cast<int>(static_cast<gETreasureDistribution>(pSet->AccessTreasureDistribution()))
                         : -1;
        mapSets[Lower(pEntity->GetName().GetText())] = iDist;
    }
    std::string strSets;
    for (auto const &kv : mapSets)
        strSets += " " + kv.first + "(" + std::to_string(kv.second) + ")";
    int iNaming = 0, iDead = 0, iOff = 0;
    if (!mapSets.empty())
        for (eCEntity *pEntity : g_arrInvEntities)
        {
            if (!pEntity->HasPropertySet(eEPropertySetType_NPC))
                continue;
            gCInventory_PS *pInv = static_cast<gCInventory_PS *>(pEntity->GetPropertySet(eEPropertySetType_Inventory));
            if (!pInv)
                continue;
            bCString const *arrSlot[5] = {&pInv->AccessTreasureSet1(), &pInv->AccessTreasureSet2(),
                                          &pInv->AccessTreasureSet3(), &pInv->AccessTreasureSet4(),
                                          &pInv->AccessTreasureSet5()};
            for (int k = 0; k < 5; ++k)
            {
                char const *str = arrSlot[k]->GetText();
                if (!str || !*str)
                    continue;
                auto it = mapSets.find(Lower(str));
                if (it == mapSets.end() || !qml::TrophySetUsable(it->second))
                    continue;
                ++iNaming;
                bool bEnabled = pEntity->IsEnabled() != GEFalse;
                bool bDead = gCEntity::IsDead(pEntity) != GEFalse;
                iDead += bDead;
                iOff += !bEnabled;
                if (!qml::TrophyCreatureShown(bEnabled, bDead))
                    break;
                STrophy t;
                bCVector const &Pos = pEntity->GetWorldPosition();
                t.fX = Pos.GetX();
                t.fY = Pos.GetY();
                t.fZ = Pos.GetZ();
                t.fDist = std::sqrt((t.fX - a_fPX) * (t.fX - a_fPX) + (t.fZ - a_fPZ) * (t.fZ - a_fPZ)) / 100.0f;
                t.iDist = it->second;
                Entity E(pEntity);
                bCUnicodeString strF = E.GetFocusName();
                GELPCUnicodeChar pF = strF;
                t.strFocus = pF && *pF ? std::wstring(pF) : Widen(pEntity->GetName().GetText());
                a_pOut->push_back(t);
                break;
            }
        }
    if (a_bLog && !mapSets.empty())
        Log("  trophy: %s in %d sets:%s; %d creatures name them, %d dead, %d not in the story, %d alive", a_strTemplate,
            static_cast<int>(mapSets.size()), strSets.c_str(), iNaming, iDead, iOff,
            static_cast<int>(a_pOut->size()));
}

GEBool SafeTrophySources(char const *a_strTemplate, GEFloat a_fPX, GEFloat a_fPZ, std::vector<STrophy> *a_pOut,
                         GEBool a_bLog)
{
    __try
    {
        TrophySourcesImpl(a_strTemplate, a_fPX, a_fPZ, a_pOut, a_bLog);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("trophy sources");
        return GEFalse;
    }
}

// creatures an item comes from: walked when the inventories were walked in this Collect, else the last result
std::vector<STrophy> const &Trophies(char const *a_strTemplate, GEFloat a_fPX, GEFloat a_fPZ, GEBool a_bLog)
{
    std::string strKey = Lower(a_strTemplate);
    if (!g_bInvIndexBuilt || g_setTrophyLooked.count(strKey))
        return g_mapTrophy[strKey];
    g_setTrophyLooked.insert(strKey);
    std::vector<STrophy> &arr = g_mapTrophy[strKey];
    arr.clear();
    SafeTrophySources(a_strTemplate, a_fPX, a_fPZ, &arr, a_bLog);
    return arr;
}

// holders of an item: walked in this Collect when allowed, else the last result
std::vector<SHeld> const &Held(char const *a_strTemplate, GEBool a_bLog)
{
    std::string strKey = Lower(a_strTemplate);
    if (!g_bInvAllowed || g_setHeldLooked.count(strKey))
        return g_mapHeld[strKey];
    LARGE_INTEGER t0, t1, f;
    ::QueryPerformanceCounter(&t0);
    if (!g_bInvIndexBuilt)
    {
        g_bInvIndexBuilt = GETrue;
        g_dwInvWalk = ::GetTickCount();
        g_bInvEverWalked = GETrue;
        g_arrInvEntities.clear();
        int iNodes = 0;
        SafeInvIndex(&g_arrInvEntities, &iNodes);
        ::QueryPerformanceCounter(&t1);
        ::QueryPerformanceFrequency(&f);
        static int s_iWalkLogs = 0;
        if (a_bLog || s_iWalkLogs < 2)
        {
            ++s_iWalkLogs;
            Log("  inventories: %d entities walked, %d with an inventory, %.1f ms", iNodes,
                static_cast<int>(g_arrInvEntities.size()), (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart);
        }
        ::QueryPerformanceCounter(&t0);
    }
    g_setHeldLooked.insert(strKey);
    std::vector<SHeld> &arr = g_mapHeld[strKey];
    arr.clear();
    int iChecked = 0;
    SafeHeld(a_strTemplate, &arr, &iChecked);
    ::QueryPerformanceCounter(&t1);
    ::QueryPerformanceFrequency(&f);
    if (a_bLog)
    {
        std::string strWho;
        for (size_t i = 0; i < arr.size() && i < 20; ++i)
            strWho += std::string(i ? ", " : " ") + Narrow(arr[i].strHolder) + " (" + (arr[i].bNpc ? "NPC " : "") +
                      arr[i].strEntity + (arr[i].iStack == 2 ? ", for sale" : arr[i].iStack == 1 ? ", plunder" : "") +
                      ")";
        Log("  held: %s in %d inventories, %.1f ms:%s", a_strTemplate, static_cast<int>(arr.size()),
            (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart, strWho.c_str());
    }
    return arr;
}

// where one item template lies / who holds it -> target entries. a_strQuest empty = "Найти: <item>" (1.11.0: the
// find file). Returns the number of entries; a_pName gets the item's name, a_pAll / a_pLying the scene counts.
int AddItemSearch(char const *a_strTemplate, std::wstring a_strQuest, std::string const &a_strQuestKey,
                  std::wstring const &a_strRegion, std::string const &a_strRegionKey, GEU32 a_uXP, GEBool a_bLog,
                  std::wstring *a_pName, int *a_pAll, int *a_pLying, int *a_pShown)
{
    GEFloat fPX = 0, fPZ = 0;
    SafePlayerPos(&fPX, &fPZ);
    size_t uBefore = g_arrEntries.size();
    {
        bCString strName(a_strTemplate);
        std::vector<SItemHit> arrHits;
        int iAll = 0;
        SafeItemsByName(&strName, &arrHits, &iAll);
        std::vector<float> arrDist;
        for (SItemHit const &h : arrHits)
            arrDist.push_back(std::sqrt((h.fX - fPX) * (h.fX - fPX) + (h.fZ - fPZ) * (h.fZ - fPZ)));
        std::vector<int> arrIdx = qml::Nearest(arrDist, MAX_ITEMS);
        std::wstring strItem;
        if (!arrIdx.empty())
            SafeFocusName(arrHits[arrIdx[0]].pEntity, &strItem);
        if (strItem.empty())
        {
            // nothing lying around to ask: the item's name from the string table (FO_<template>), if there is one
            std::string strId = std::string("FO_") + a_strTemplate;
            strItem = LocString(strId.c_str());
            if (strItem == Widen(strId.c_str()))
                strItem.clear();
        }
        if (strItem.empty())
            strItem = Widen(a_strTemplate);
        // a recipe's focus name is the product's ("Нагрудник" for It_Recipe_Breastplate, 1.11.0)
        if (qml::IsRecipeTemplate(a_strTemplate) && strItem.rfind(L"Рецепт", 0) != 0)
            strItem = L"Рецепт: " + strItem;
        if (a_strQuest.empty())
            a_strQuest = L"Найти: " + strItem;
        std::wstring const &strQuest = a_strQuest;
        std::string const &strQuestKey = a_strQuestKey;
        std::wstring const &strRegion = a_strRegion;
        std::string const &strRegionKey = a_strRegionKey;
        std::string strTemplate = Lower(a_strTemplate);
        *a_pName = strItem;
        *a_pAll = iAll;
        *a_pLying = static_cast<int>(arrHits.size());
        *a_pShown = static_cast<int>(arrIdx.size());
        for (int k : arrIdx)
        {
            SItemHit const &h = arrHits[k];
            SEntry e;
            e.iKind = EKind_Target;
            e.strQuest = strQuest;
            e.strQuestKey = strQuestKey;
            e.strNpc = strItem;
            e.strNpcId = qml::ItemId(strTemplate, h.fX, h.fZ);
            e.strRegion = strRegion;
            e.strRegionKey = strRegionKey;
            e.uXP = a_uXP;
            e.fX = h.fX;
            e.fY = h.fY;
            e.fZ = h.fZ;
            e.strAction = qml::LyingAction(qml::IsFindKey(strQuestKey) ? std::wstring() : strItem);
            e.iTgt = qml::ETI_Item;
            g_arrEntries.push_back(e);
            ++g_arrKindCount[EKind_Target];
        }
        if (arrHits.empty())
        {
            std::vector<SHeld> const &arrHeld = Held(a_strTemplate, a_bLog);
            if (qml::TrophySearched(arrHeld.empty(), a_strQuestKey.compare(0, 5, "find:") == 0))
            {
                // 1.13.18: nobody has it (1.13.19: or the player looks for it - find list) - the creatures it is skinned off / looted from
                std::vector<STrophy> const &arrTr = Trophies(a_strTemplate, fPX, fPZ, a_bLog);
                std::vector<float> arrTDist;
                for (STrophy const &t : arrTr)
                    arrTDist.push_back(std::sqrt((t.fX - fPX) * (t.fX - fPX) + (t.fZ - fPZ) * (t.fZ - fPZ)));
                for (int k : qml::Nearest(arrTDist, MAX_TROPHY))
                {
                    STrophy const &t = arrTr[k];
                    SEntry e;
                    e.iKind = EKind_Target;
                    e.strQuest = strQuest;
                    e.strQuestKey = strQuestKey;
                    e.strNpc = t.strFocus;
                    e.strNpcId = "trophy:" + qml::ItemId(strTemplate, t.fX, t.fZ);
                    e.strRegion = strRegion;
                    e.strRegionKey = strRegionKey;
                    e.uXP = a_uXP;
                    e.fX = t.fX;
                    e.fY = t.fY;
                    e.fZ = t.fZ;
                    e.strAction = qml::TrophyAction(t.iDist, t.strFocus, qml::IsFindKey(strQuestKey) ? std::wstring() : strItem);
                    e.iTgt = qml::ETI_Kill;
                    g_arrEntries.push_back(e);
                    ++g_arrKindCount[EKind_Target];
                }
                if (a_bLog && !arrTr.empty())
                    Log("  trophy: %s - %d creatures marked, nearest %.0f m", a_strTemplate,
                        static_cast<int>(arrTr.size() < MAX_TROPHY ? arrTr.size() : MAX_TROPHY),
                        arrTDist.empty() ? 0.0f : *std::min_element(arrTDist.begin(), arrTDist.end()) / 100.0f);
            }
            std::vector<float> arrHDist;
            for (SHeld const &h : arrHeld)
                arrHDist.push_back(std::sqrt((h.fX - fPX) * (h.fX - fPX) + (h.fZ - fPZ) * (h.fZ - fPZ)));
            for (int k : qml::Nearest(arrHDist, MAX_ITEMS))
            {
                SHeld const &h = arrHeld[k];
                std::wstring strHolder = h.strHolder.empty() ? Widen(h.strEntity.c_str()) : h.strHolder;
                if (strHolder.empty())
                    strHolder = L"?";
                SEntry e;
                e.iKind = EKind_Target;
                e.strQuest = strQuest;
                e.strQuestKey = strQuestKey;
                e.strNpc = strHolder;
                // an NPC: the same marker as its other quests, live position; a chest: one marker per place
                e.strNpcId = h.bNpc && !h.strEntity.empty() ? Lower(h.strEntity.c_str())
                                                            : "inv:" + qml::ItemId(strTemplate, h.fX, h.fZ);
                e.strEntity = h.bNpc ? h.strEntity : std::string();
                e.strRegion = strRegion;
                e.strRegionKey = strRegionKey;
                e.uXP = a_uXP;
                e.fX = h.fX;
                e.fY = h.fY;
                e.fZ = h.fZ;
                e.strAction = qml::HolderAction(h.bNpc != GEFalse, h.iStack, qml::IsFindKey(strQuestKey) ? std::wstring() : strItem,
                                                strHolder);
                e.iTgt = qml::ETI_Item;
                if (qml::CarriedByNpc(h.bNpc != GEFalse, h.iStack))
                {
                    gCInfo_PS *pGiveInfo = nullptr;
                    int iTalk = NpcTalkGives(strTemplate, Lower(h.strEntity.c_str()), &pGiveInfo);
                    e.strAction = qml::CarriedAction(iTalk, qml::IsFindKey(strQuestKey) ? std::wstring() : strItem, strHolder);
                    e.iTgt = qml::CarriedIcon(iTalk);
                    if (qml::CarriedLater(iTalk))
                    {
                        e.bLater = true; // grey, like the other "потом" steps
                        e.uXP = 0;
                    }
                    if (a_bLog)
                    {
                        static char const *const s_arrCarried[] = {"no talk gives it: steal / take",
                                                                   "a talk hands it out now", "its talk is not open yet"};
                        Log("  carried: %s by %s - %s%s%s", strTemplate.c_str(), h.strEntity.c_str(), s_arrCarried[iTalk],
                            pGiveInfo ? ": " : "", pGiveInfo ? pGiveInfo->GetName().GetText() : "");
                        if (pGiveInfo && iTalk == 2)
                            LogReadyInfo(nullptr, pGiveInfo, -1);
                    }
                }
                g_arrEntries.push_back(e);
                ++g_arrKindCount[EKind_Target];
            }
        }
    }
    return static_cast<int>(g_arrEntries.size() - uBefore);
}

void AddQuestItems(gCQuest_PS *a_pQuest, STargets const &a_Targets, GEBool a_bLog)
{
    static int s_iLogs = 0;
    std::wstring strQuest = LocString(a_pQuest->GetLogTopic().GetID().GetText());
    if (strQuest.empty())
        strQuest = Widen(a_pQuest->GetName().GetText());
    std::string strQuestKey = Lower(a_pQuest->GetName().GetText());
    std::string strRegionKey;
    std::wstring strRegion = RegionName(a_pQuest->GetFolder().GetText(), strRegionKey);
    for (int i = 0; i < a_Targets.iCount; ++i)
    {
        if (a_Targets.arrAmount[i] > 0 && a_Targets.arrCounter[i] >= static_cast<GEI32>(a_Targets.arrAmount[i]))
            continue;
        std::wstring strItem;
        int iAll = 0, iLying = 0, iShown = 0;
        AddItemSearch(a_Targets.arrNames[i], strQuest, strQuestKey, strRegion, strRegionKey,
                      a_pQuest->GetExperiencePoints(), a_bLog, &strItem, &iAll, &iLying, &iShown);
        if (a_bLog && s_iLogs < 60)
        {
            ++s_iLogs;
            Log("  items: %s %s '%s': %d in the scene, %d lying, %d shown (need %u, counter %d)",
                a_pQuest->GetName().GetText(), a_Targets.arrNames[i], Narrow(strItem).c_str(), iAll, iLying, iShown,
                a_Targets.arrAmount[i], a_Targets.arrCounter[i]);
        }
    }
}

// 1.11.0: items the player looks for (Ini\QuestMarkers.find.txt, one template per line): "where is the breastplate
// for the first-class armour" - a section "Ищу предметы", one focus per item.
void AddWantedItems(GEBool a_bLog, std::vector<std::pair<std::string, std::wstring>> *a_pWanted)
{
    std::FILE *f = nullptr;
    if (fopen_s(&f, "Ini\\QuestMarkers.find.txt", "rb") || !f)
        return;
    char line[256];
    int iCount = 0;
    while (std::fgets(line, sizeof(line), f) && iCount < 40)
    {
        std::string strTemplate = qml::ParseFindLine(line);
        if (strTemplate.empty())
            continue;
        ++iCount;
        std::wstring strItem;
        int iAll = 0, iLying = 0, iShown = 0;
        int n = AddItemSearch(strTemplate.c_str(), std::wstring(), "find:" + Lower(strTemplate.c_str()),
                              L"Ищу предметы", "find", 0, a_bLog, &strItem, &iAll, &iLying, &iShown);
        a_pWanted->emplace_back(strTemplate, strItem);
        if (a_bLog)
            Log("  find: %s '%s': %d in the scene, %d lying, %d entries, player has it %d", strTemplate.c_str(),
                Narrow(strItem).c_str(), iAll, iLying, n, SafePlayerHas(strTemplate.c_str()));
    }
    std::fclose(f);
}

DWORD g_dwLastCollect = 0; // GetTickCount of the last Collect (map or world)
GEBool g_bEverCollected = GEFalse;

// 1.13.45: where the paint was when an exception came (16:19 log: 3 access violations, no clue where)
char const *volatile g_strStage = "";
char const *volatile g_strStageAfter = "";
void Stage(char const *a_strStage)
{
    g_strStage = a_strStage;
    g_strStageAfter = "";
}

int SafeGiveAmount(gCInfo_PS *a_pInfo, char const *a_strItem);
int SafePlayerCount(char const *a_strItem);
// 1.13.46: a talk whose cond items the player does not have yet (qml::CondItemsMissing)
bool TalkItemsMissing(gCInfo_PS *a_pInfo)
{
    char arrItems[4][96];
    int iItems = SafeCondItems(a_pInfo, arrItems);
    std::vector<std::pair<int, int>> arr;
    for (int k = 0; k < iItems && k < 4; ++k)
        arr.push_back({SafePlayerCount(arrItems[k]), SafeGiveAmount(a_pInfo, arrItems[k])});
    return qml::CondItemsMissing(arr);
}

void Collect(GEBool a_bQuiet = GEFalse)
{
    Stage("collect");
    g_bCollectQuiet = a_bQuiet;
    g_bInvIndexBuilt = GEFalse;
    g_setHeldLooked.clear();
    g_setTrophyLooked.clear();
    g_bInvAllowed = !a_bQuiet || !g_bInvEverWalked || ::GetTickCount() - g_dwInvWalk >= 120000;
    g_dwLastCollect = ::GetTickCount();
    g_bEverCollected = GETrue;
    LARGE_INTEGER tStart, tEnd, tFreq;
    ::QueryPerformanceCounter(&tStart);
    ::QueryPerformanceFrequency(&tFreq);
    // 1.13.37: time of each part (world collections stutter: 86-274 ms in one frame)
    g_uAvailCalls = 0;
    g_llAvailTicks = 0;
    std::vector<std::pair<std::string, double>> arrLaps;
    LARGE_INTEGER tLap = tStart;
    auto Lap = [&](char const *a_strPart) {
        LARGE_INTEGER t;
        ::QueryPerformanceCounter(&t);
        arrLaps.push_back({a_strPart, 1000.0 * (t.QuadPart - tLap.QuadPart) / tFreq.QuadPart});
        tLap = t;
        g_strStageAfter = a_strPart;
    };
    g_arrEntries.clear();
    std::set<std::string> setDisabled; // kept over the collection: no flash of a switched-off NPC every 30 s
    for (SNpcMarker const &m : g_arrMarkers)
        if (m.bDisabled)
            setDisabled.insert(m.strNpcId);
    g_arrMarkers.clear();
    std::memset(g_arrKindCount, 0, sizeof(g_arrKindCount));
    gCQuestManager_PS *pQM = gCQuestManager_PS::GetInstance();
    gCInfoManager_PS *pIM = gCInfoManager_PS::GetInstance();
    if (!pQM || !pIM)
        return;
    g_bPlayerPos = SafePlayerPos(&g_fPlayerX, &g_fPlayerZ);

    struct SCand
    {
        gCInfo_PS *pInfo;
        int iCond;
    };
    std::unordered_map<std::string, std::vector<SCand>> mapTurnIn, mapGive, mapTalk;
    bTPtrArray<gCInfo_PS *> &arrInfos = pIM->AccessInfos();
    PrepareFacts(arrInfos); // 1.13.38
    Lap("script facts");
    std::unordered_map<std::string, gCInfo_PS *> mapInfoByName;
    for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
        if (arrInfos[i])
            mapInfoByName[Lower(arrInfos[i]->GetName().GetText())] = arrInfos[i];

    Lap("start");
    // 1.4.0: Kliff's talk after "weapons for Reddock" counted as available. A talk with a parent is offered only
    // inside the parent's branch, so the whole chain of parents has to be available too.
    // Game.dll (checked 2026-12-10): gCInfoManager_PS::GetInfoList builds the dialog menu from infos whose Parent is
    // empty (children only in the child menu after their parent was chosen), of types Refuse/Important/QuestRunning/
    // News/Info/Parent, each passing IsAvailable. So the info and every parent up the chain must be available.
    // 1.4.2 also required parents of type Parent and dropped Comment infos: that hid real turn-ins (Sigmor, Amul,
    // Asam: parents of other types; Shakyor: a comment the NPC says by itself when the player comes near).
    auto Reachable = [&](gCInfo_PS *a_pInfo) -> GEBool {
        gCInfo_PS *p = a_pInfo;
        for (int iDepth = 0; p && iDepth < 8; ++iDepth)
        {
            if (SafeIsAvailable(p) != 1)
                return GEFalse;
            // 1.6.8: Amul/Asam (temple of Bakaresh, Ishtar) - the turn-in is a child of a talk with condition
            // EnclaveFriend (24) / PoliticalFriend (25): the reputation check. IsAvailable passes it (the check is made
            // elsewhere), so a not yet chosen parent of that kind means "needs reputation": not a turn-in yet.
            if (p != a_pInfo)
            {
                int iParentCond = static_cast<int>(static_cast<gEInfoCondType>(p->GetConditionType()));
                if ((iParentCond == gEInfoCondType_EnclaveFriend || iParentCond == gEInfoCondType_PoliticalFriend) &&
                    !p->GetInfoGiven())
                    return GEFalse;
            }
            char const *strParent = p->GetParent().GetText();
            if (!strParent || !*strParent)
                return GETrue;
            auto it = mapInfoByName.find(Lower(strParent));
            if (it == mapInfoByName.end())
                return GETrue; // unknown parent: trust the talk itself
            p = it->second;
        }
        return GETrue;
    };
    std::set<std::string> setChildQuest; // "parent|quest": a talk of that quest under that menu (1.13.5)
    // 1.13.7: ordinary talks (cond General) of a not yet started quest. ARP starts its quests this way
    // (ARP_Knight_Kapdun_03 -> ARP_Knight_Erant_Bounty_Kapdun, no RunQuest anywhere): offers when the quest has no
    // offer talk of its own the player can have now (1.13.8: Hanson_BringFur has an Activator talk that needs
    // Hanson_Outdoor - not reachable, yet Hanson gives the quest by the ordinary talk) (qml::GeneralOfferShown)
    std::unordered_map<std::string, std::vector<SCand>> mapGeneral;
    int iGeneralOffers = 0;
    std::unordered_map<std::string, std::string> mapUmbrella; // 1.13.23: quest key -> key of the quest its talks log to
    for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
    {
        gCInfo_PS *pInfo = arrInfos[i];
        if (!pInfo)
            continue;
        char const *strQuest = pInfo->GetQuest().GetText();
        if (!strQuest || !*strQuest)
            continue;
        std::string strOwner = Lower(pInfo->GetOwner().GetText());
        if (strOwner.empty() || strOwner == "world_mcp" || strOwner == "pc_hero")
            continue;
        int iCond = static_cast<int>(static_cast<gEInfoCondType>(pInfo->GetConditionType()));
        {
            std::string strQK = Lower(strQuest);
            if (!mapUmbrella.count(strQK))
            {
                char strLog[96];
                if (SafeQuestLogOf(pInfo, strQuest, strLog, sizeof(strLog)))
                    mapUmbrella[strQK] = Lower(strLog);
            }
        }
        char const *strInfoParent = pInfo->GetParent().GetText();
        if (strInfoParent && *strInfoParent)
            setChildQuest.insert(Lower(strInfoParent) + "|" + Lower(strQuest));
        if (iCond == gEInfoCondType_Success || iCond == gEInfoCondType_Delivery || iCond == gEInfoCondType_PartDelivery)
            mapTurnIn[Lower(strQuest)].push_back({pInfo, iCond});
        else if (iCond == gEInfoCondType_Open || iCond == gEInfoCondType_Activator || iCond == gEInfoCondType_Ready)
            mapGive[Lower(strQuest)].push_back({pInfo, iCond});
        else if (iCond == gEInfoCondType_Running)
            mapTalk[Lower(strQuest)].push_back({pInfo, iCond}); // talks about a running quest (hints, next step)
        else if (iCond == gEInfoCondType_General)
            mapGeneral[Lower(strQuest)].push_back({pInfo, iCond}); // may start the quest (ARP), 1.13.7
    }

    Lap("offers");
    // 1.13.1: "quest|owner" of every talk the player can have now (not given or permanent, branch available) -
    // a Report target ("find and talk to X") is shown only when X has one
    std::set<std::string> setQuestTalk;
    std::set<std::string> setQuestTalkData; // 1.13.36: "quest|owner" of a talk still to have (now or later)
    std::unordered_map<std::string, std::vector<gCInfo_PS *>> mapOwnerInfos; // 1.13.24: owner (lower) -> talks
    for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
    {
        gCInfo_PS *pInfo = arrInfos[i];
        if (!pInfo)
            continue;
        mapOwnerInfos[Lower(pInfo->GetOwner().GetText())].push_back(pInfo);
        char const *strQuest = pInfo->GetQuest().GetText();
        if (!strQuest || !*strQuest || (pInfo->GetInfoGiven() && !pInfo->GetPermanent()))
            continue;
        std::string strQO = Lower(strQuest) + "|" + Lower(pInfo->GetOwner().GetText());
        setQuestTalkData.insert(strQO); // 1.13.36: a talk of the quest still to have, available or not
        if (Reachable(pInfo))
            setQuestTalk.insert(strQO);
    }

    // 1.13.24: does the NPC have any talk the player can have now (else the dialog does not open)? Cached per Collect.
    std::unordered_map<std::string, bool> mapAnyTalk;
    auto NpcHasAnyTalk = [&](std::string const &a_strOwner) -> bool {
        auto itC = mapAnyTalk.find(a_strOwner);
        if (itC != mapAnyTalk.end())
            return itC->second;
        bool b = false;
        auto it = mapOwnerInfos.find(a_strOwner);
        if (it != mapOwnerInfos.end())
            for (gCInfo_PS *p : it->second)
                if ((!p->GetInfoGiven() || p->GetPermanent()) && Reachable(p))
                {
                    b = true;
                    break;
                }
        mapAnyTalk[a_strOwner] = b;
        return b;
    };

    std::unordered_map<std::string, std::wstring> mapNpcNames;
    std::unordered_map<std::string, SPos> mapPos;
    gCInfo_PS *pAnyInfo = nullptr;
    for (GEInt i = 0; i < arrInfos.GetCount() && !pAnyInfo; ++i)
        pAnyInfo = arrInfos[i];
    // returns: 0 shown (or already shown for this quest), 1 not found in the world / parked, 2 dead, 3 no name, 5 switched-off NPC (1.11.1)
    auto AddEntity = [&](gCQuest_PS *a_pQuest, bCString const &strOwner, int a_iKind, bool a_bDest = false) -> int {
        if (!pAnyInfo)
            return 3;
        gCInfo_PS *a_pInfo = pAnyInfo;
        std::string strId = Lower(strOwner.GetText());
        if (strId.empty() || strId == "pc_hero")
            return 3;
        auto itP = mapPos.find(strId);
        if (itP == mapPos.end())
        {
            SPos Pos = {};
            SafeEntityPos(a_pInfo, &strOwner, &Pos);
            itP = mapPos.emplace(strId, Pos).first;
        }
        if (!itP->second.bFound)
            return 1;
        if (itP->second.bDead)
            return 2;
        if (!qml::OwnerShown(itP->second.bNpc != GEFalse, itP->second.bEnabled != GEFalse))
        {
            static int s_iOffLogs = 0;
            if (s_iOffLogs++ < 40)
                Log("  switched off: %s - no entry", strOwner.GetText());
            return 5;
        }
        // one entry per (quest, NPC); no quest (1.10.0: giving talks) - the caller fills in the quest fields
        std::wstring strQuest;
        if (a_pQuest)
        {
            strQuest = LocString(a_pQuest->GetLogTopic().GetID().GetText());
            if (strQuest.empty())
                strQuest = Widen(a_pQuest->GetName().GetText());
            for (SEntry const &e : g_arrEntries)
                if (e.strNpcId == strId && e.strQuestKey == Lower(a_pQuest->GetName().GetText()))
                    return 0;
        }
        auto itN = mapNpcNames.find(strId);
        if (itN == mapNpcNames.end())
        {
            std::string strFo = "FO_" + std::string(strOwner.GetText());
            std::wstring strName = LocString(strFo.c_str());
            if (strName == Widen(strFo.c_str()))
                strName.clear();
            if (strName.empty() && itP->second.pEntity)
                SafeFocusName(itP->second.pEntity, &strName); // a thing: its focus name ("Священный огонь")
            if (strName.empty())
                strName = Widen(strOwner.GetText());
            itN = mapNpcNames.emplace(strId, strName).first;
        }
        SEntry e;
        e.iKind = a_iKind;
        e.strQuest = strQuest;
        e.strQuestKey = a_pQuest ? Lower(a_pQuest->GetName().GetText()) : std::string();
        e.strNpc = itN->second;
        e.strNpcId = strId;
        if (a_pQuest)
        {
            e.strRegion = RegionName(a_pQuest->GetFolder().GetText(), e.strRegionKey);
            e.uXP = a_pQuest->GetExperiencePoints();
        }
        e.fX = itP->second.fX;
        e.fY = itP->second.fY;
        e.fZ = itP->second.fZ;
        e.strEntity = strOwner.GetText();
        e.strAction = qml::ActionText(a_iKind, a_pQuest ? static_cast<int>(static_cast<gEQuestType>(a_pQuest->GetType())) : 0,
                                      a_bDest, e.strNpc);
        if (!itP->second.bNpc && a_iKind != EKind_Target)
            e.strAction = qml::ThingAction(a_iKind, e.strNpc);
        if (a_iKind == EKind_Target)
            e.iTgt = qml::TargetIcon(a_pQuest ? static_cast<int>(static_cast<gEQuestType>(a_pQuest->GetType())) : -1,
                                     a_bDest);
        g_arrEntries.push_back(e);
        ++g_arrKindCount[a_iKind];
        return 0;
    };
    auto AddEntry = [&](gCQuest_PS *a_pQuest, gCInfo_PS *a_pInfo, int a_iKind) {
        AddEntity(a_pQuest, a_pInfo->GetOwner(), a_iKind);
    };
    int iTargetLogs = 0, iHiddenLogs = 0;
    static int s_iTargetCollects = 0;
    GEBool bLogTargets = !a_bQuiet && s_iTargetCollects++ < 2;
    auto AddTargets = [&](gCQuest_PS *a_pQuest) {
        STargets T;
        if (!SafeQuestTargets(a_pQuest, &T))
            return;
        // HasItems: item templates, not places. Report quests are shown: their target is whom to find / talk to
        // (1.5.1: "find Sinikar"); an NPC already shown for the quest is not repeated (AddEntity).
        if (T.iType == gEQuestType_HasItems)
        {
            if (bLogTargets && iTargetLogs < 300)
            {
                ++iTargetLogs;
                Log("  target: %s '%s' type 0 (items, see the items line)", a_pQuest->GetName().GetText(),
                    Narrow(LocString(a_pQuest->GetLogTopic().GetID().GetText())).c_str());
            }
            AddQuestItems(a_pQuest, T, bLogTargets);
            return;
        }
        // every target and what became of it (1.6.2: "find the slave" from Sinikar not on the map)
        static char const *const s_arrResult[] = {"shown", "NOT FOUND", "dead", "no name", "done", "switched off",
                                                  "no talk with it", "shown grey: no talk now",
                                                  "shown grey: own talk later", "dead, living ones of the name shown"};
        std::string strQuestLower = Lower(a_pQuest->GetName().GetText());
        bool bHasTitle = !LocString(a_pQuest->GetLogTopic().GetID().GetText()).empty();
        std::string s;
        for (int i = 0; i < T.iCount; ++i)
        {
            int r = 4; // a target whose counter has reached its amount is done
            if (!(T.arrAmount[i] > 0 && T.arrCounter[i] >= static_cast<GEI32>(T.arrAmount[i])))
            {
                std::string strTgt = Lower(T.arrNames[i]);
                bool bQuestTalk = setQuestTalk.count(strQuestLower + "|" + strTgt) != 0;
                bool bTalkLater = !bQuestTalk && setQuestTalkData.count(strQuestLower + "|" + strTgt) != 0;
                int iState = qml::ReportTargetState(T.iType, bQuestTalk, bHasTitle,
                                                    T.iType == qml::EQT_Report && !bQuestTalk && bHasTitle &&
                                                            !bTalkLater
                                                        ? NpcHasAnyTalk(strTgt)
                                                        : true,
                                                    bTalkLater);
                if (iState == 0)
                    r = 6;
                else
                {
                    size_t uBefore = g_arrEntries.size();
                    r = AddEntity(a_pQuest, bCString(T.arrNames[i]), EKind_Target);
                    if (r == 2) // 1.13.36: the one GetEntity finds is dead - others of the name may live
                    {
                        std::vector<SLiving> arrLive;
                        bCString strName(T.arrNames[i]);
                        SafeLivingByName(&strName, &arrLive);
                        std::vector<float> arrDist;
                        for (SLiving const &v : arrLive)
                            arrDist.push_back(std::sqrt((v.fX - g_fPlayerX) * (v.fX - g_fPlayerX) +
                                                        (v.fZ - g_fPlayerZ) * (v.fZ - g_fPlayerZ)));
                        int iMarks = qml::KillMarks(T.arrAmount[i], T.arrCounter[i], static_cast<int>(arrLive.size()));
                        std::vector<int> arrIdx = qml::Nearest(arrDist, iMarks);
                        // the dead one returned before its name was read: name from the string table (FO_<name>)
                        std::string strFoT = std::string("FO_") + T.arrNames[i];
                        std::wstring strNm = LocString(strFoT.c_str());
                        if (strNm.empty() || strNm == Widen(strFoT.c_str()))
                            strNm = Widen(T.arrNames[i]);
                        for (size_t k = 0; k < arrIdx.size(); ++k)
                        {
                            SLiving const &v = arrLive[arrIdx[k]];
                            std::string strId = strTgt + "#" + std::to_string(k + 1);
                            SPos P = {};
                            P.bFound = GETrue;
                            P.bNpc = GETrue;
                            P.bEnabled = GETrue;
                            P.fX = v.fX, P.fY = v.fY, P.fZ = v.fZ;
                            mapPos[strId] = P;
                            mapNpcNames[strId] = strNm;
                            size_t uB = g_arrEntries.size();
                            if (AddEntity(a_pQuest, bCString(strId.c_str()), EKind_Target) == 0 && g_arrEntries.size() > uB)
                            {
                                g_arrEntries.back().strEntity.clear(); // no live position: that name is the dead one
                                r = 9;
                            }
                        }
                    }
                    bool bTrade = false, bTeach = false, bParty = false;
                    if (iState == 2)
                    {
                        auto itP = mapPos.find(strTgt);
                        if (itP != mapPos.end())
                            SafeDialogServices(itP->second.pEntity, &bTrade, &bTeach, &bParty);
                        if (qml::DialogOpens(false, bTrade, bTeach, bParty))
                            iState = 1;
                    }
                    if (iState == 3 && g_arrEntries.size() > uBefore)
                    {
                        // 1.13.36: the NPC's own talk of this quest is not open yet (Roland: all towns first)
                        SEntry &e = g_arrEntries.back();
                        e.bLater = true;
                        e.strAction = qml::LaterTalkAction(e.strNpc);
                        e.uXP = 0;
                        --g_arrKindCount[EKind_Target];
                        r = 8;
                    }
                    if (iState == 2 && g_arrEntries.size() > uBefore)
                    {
                        // 1.13.24: no talk at all now - grey, only for the quest in focus (like "уже поговорил")
                        SEntry &e = g_arrEntries.back();
                        e.bLater = true;
                        e.strAction = e.strNpc + L": пока не о чем говорить";
                        e.uXP = 0;
                        --g_arrKindCount[EKind_Target];
                        r = 7;
                    }
                }
            }
            char buf[200];
            qml::AppendF(buf, sizeof(buf), 0, " %s(%u/%d %s)", T.arrNames[i], T.arrAmount[i], T.arrCounter[i],
                         s_arrResult[r]);
            s += buf;
        }
        if (T.strDestination)
        {
            // 1.13.29: only escort quests bring someone there; otherwise it is whom to report to afterwards
            bool bBring = qml::DestinationIsBring(T.iType);
            bool bRob = qml::DestinationIsPlunder(T.iType);
            size_t uBefore = g_arrEntries.size();
            int r = AddEntity(a_pQuest, bCString(T.strDestination), bBring || bRob ? EKind_Target : EKind_Running,
                              bBring);
            if (g_arrEntries.size() > uBefore)
            {
                SEntry &e = g_arrEntries.back();
                if (bRob)
                {
                    e.strAction = L"ограбить " + e.strNpc;
                    e.iTgt = qml::ETI_Plunder;
                }
                else if (!bBring)
                    e.strAction = qml::LaterTurnInAction(e.strNpc);
            }
            s += std::string(" -> ") + T.strDestination + "(" + s_arrResult[r] + ")";
        }
        if (bLogTargets && iTargetLogs < 300)
        {
            ++iTargetLogs;
            Log("  target: %s '%s' type %d:%s", a_pQuest->GetName().GetText(),
                Narrow(LocString(a_pQuest->GetLogTopic().GetID().GetText())).c_str(), T.iType,
                s.empty() ? " (none)" : s.c_str());
        }
    };

    // 1.13.48: an offer talk that opens in the same dialogue after ordinary talks of the NPC (qml::FactsObtainable).
    // Known = game events in the player's memory plus the names of talks already had. Read on first use.
    int iChainOffers = 0;
    bool bKnownRead = false;
    std::set<std::string> setKnown;
    auto Known = [&](std::string const &a_strFact) -> bool {
        if (!bKnownRead)
        {
            bKnownRead = true;
            std::vector<std::string> arrMem;
            SafePlayerKnowsList(&arrMem);
            setKnown.insert(arrMem.begin(), arrMem.end());
            for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
                if (arrInfos[i] && arrInfos[i]->GetInfoGiven())
                    setKnown.insert(Lower(arrInfos[i]->GetName().GetText()));
        }
        return setKnown.count(a_strFact) != 0;
    };
    auto Missing = [&](gCInfo_PS *a_pInfo, bool *a_pKnowsNotHit) -> std::vector<std::string> {
        std::vector<std::string> arrKnows, arrNot, arrMissing;
        SafeKnowsList(a_pInfo, false, &arrKnows);
        SafeKnowsList(a_pInfo, true, &arrNot);
        for (std::string const &s : arrKnows)
            if (!Known(s))
                arrMissing.push_back(s);
        *a_pKnowsNotHit = false;
        for (std::string const &s : arrNot)
            if (Known(s))
                *a_pKnowsNotHit = true;
        return arrMissing;
    };
    auto ChainOffer = [&](gCInfo_PS *a_pOffer, std::string *a_pLead) -> bool {
        char const *strParent = a_pOffer->GetParent().GetText();
        if (strParent && *strParent)
            return false; // a child talk: its menu decides (not handled)
        bool bNotHit = false;
        std::vector<std::string> arrMissing = Missing(a_pOffer, &bNotHit);
        if (arrMissing.empty() || bNotHit || SafeTalkOnlyKnows(a_pOffer) != 1 ||
            (a_pOffer->GetInfoGiven() && !a_pOffer->GetPermanent()))
            return false;
        auto itO = mapOwnerInfos.find(Lower(a_pOffer->GetOwner().GetText()));
        if (itO == mapOwnerInfos.end())
            return false;
        // only talks that set a wanted fact are read (IsAvailable is not called on all quest-less talks)
        std::vector<std::string> arrWanted = arrMissing;
        std::vector<qml::SLeadTalk> arrLeads;
        std::set<gCInfo_PS *> setSeen;
        for (int iRound = 0; iRound < 4; ++iRound)
        {
            size_t uWanted = arrWanted.size();
            for (gCInfo_PS *p : itO->second)
            {
                if (!p || p == a_pOffer || setSeen.count(p))
                    continue;
                qml::SLeadTalk t;
                t.strName = Lower(p->GetName().GetText());
                t.arrSets = Facts(p).arrSetsEvents;
                bool bWanted = false;
                for (std::string const &w : arrWanted)
                    if (qml::LeadProvides(t, w))
                        bWanted = true;
                if (!bWanted)
                    continue;
                setSeen.insert(p);
                t.bDone = p->GetInfoGiven() && !p->GetPermanent();
                if (!t.bDone)
                {
                    t.bOpenNow = qml::LeadOpenNow(Reachable(p) != GEFalse,
                                                  static_cast<int>(static_cast<gEInfoCondType>(p->GetConditionType())));
                    if (!t.bOpenNow)
                    {
                        bool bLeadNotHit = false;
                        t.arrMissing = Missing(p, &bLeadNotHit);
                        char const *strLP = p->GetParent().GetText();
                        int iLC = static_cast<int>(static_cast<gEInfoCondType>(p->GetConditionType()));
                        t.bClean = !bLeadNotHit && (!strLP || !*strLP) && iLC == gEInfoCondType_General &&
                                   SafeTalkOnlyKnows(p) == 1;
                        if (t.bClean)
                            qml::AddWantedFacts(t.arrMissing, arrWanted);
                    }
                }
                arrLeads.push_back(std::move(t));
            }
            if (arrWanted.size() == uWanted)
                break;
        }
        if (!qml::ChainOfferShown(a_pOffer->GetInfoGiven() != GEFalse, a_pOffer->GetPermanent() != GEFalse, true, false,
                                  arrMissing, arrLeads))
            return false;
        // 1.13.49: the log names every talk read (open now or later), not only the first open one
        for (qml::SLeadTalk const &t : arrLeads)
            if (!t.bDone)
                *a_pLead += (a_pLead->empty() ? "" : ", ") + t.strName + (t.bOpenNow ? "(open)" : "(later)");
        return true;
    };

    Lap("talk sets");
    bTObjArray<bTAutoPOSmartPtr<gCQuest_PS>> &arrQuests = pQM->AccessQuests();
    std::vector<std::pair<gCQuest_PS *, gCInfo_PS *>> arrLaterTurnIns; // 1.13.28: turn-ins not available yet
    for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
    {
        gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(arrQuests[i]);
        if (!pQuest)
            continue;
        int iStatus = static_cast<int>(static_cast<gEQuestStatus>(pQuest->GetStatus()));
        std::string strKey = Lower(pQuest->GetName().GetText());
        if (iStatus == gEQuestStatus_Open)
        {
            auto itG = mapGive.find(strKey);
            int iOffers = 0; // offer talks of the quest the player can have now
            if (itG != mapGive.end())
                for (SCand const &c : itG->second)
                {
                    if (!Reachable(c.pInfo))
                        continue;
                    int iInfoType = static_cast<int>(static_cast<gEInfoType>(c.pInfo->GetType()));
                    bool bChild = setChildQuest.count(Lower(c.pInfo->GetName().GetText()) + "|" + strKey) != 0;
                    if (!qml::OfferShown(iInfoType, bChild))
                    {
                        if (bLogTargets)
                            Log("  offer: %s info %s owner %s is a menu without a talk of the quest - no marker",
                                pQuest->GetName().GetText(), c.pInfo->GetName().GetText(), c.pInfo->GetOwner().GetText());
                        continue;
                    }
                    AddEntry(pQuest, c.pInfo, EKind_Take);
                    ++iOffers;
                }
            auto itGen = mapGeneral.find(strKey);
            int iGenHere = 0; // general offers of this quest
            if (itGen != mapGeneral.end() && iOffers == 0)
                for (SCand const &c : itGen->second)
                {
                    if (!qml::GeneralOfferShown(iOffers != 0, c.pInfo->GetInfoGiven() != GEFalse,
                                                c.pInfo->GetPermanent() != GEFalse, Reachable(c.pInfo) != GEFalse))
                        continue;
                    int iInfoType = static_cast<int>(static_cast<gEInfoType>(c.pInfo->GetType()));
                    if (!qml::OfferShown(iInfoType,
                                         setChildQuest.count(Lower(c.pInfo->GetName().GetText()) + "|" + strKey) != 0))
                        continue;
                    ++iGeneralOffers;
                    ++iGenHere;
                    if (bLogTargets)
                        Log("  general offer: %s '%s' info %s owner %s - take marker", pQuest->GetName().GetText(),
                            Narrow(LocString(pQuest->GetLogTopic().GetID().GetText())).c_str(),
                            c.pInfo->GetName().GetText(), c.pInfo->GetOwner().GetText());
                    AddEntry(pQuest, c.pInfo, EKind_Take);
                }
            // 1.13.48: the offer opens later in the same dialogue, after ordinary talks that set what it needs
            if (itG != mapGive.end() && iOffers == 0 && iGenHere == 0)
                for (SCand const &c : itG->second)
                {
                    int iInfoType = static_cast<int>(static_cast<gEInfoType>(c.pInfo->GetType()));
                    if (!qml::OfferShown(iInfoType,
                                         setChildQuest.count(Lower(c.pInfo->GetName().GetText()) + "|" + strKey) != 0))
                        continue;
                    std::string strLead;
                    if (!ChainOffer(c.pInfo, &strLead))
                        continue;
                    ++iChainOffers;
                    if (bLogTargets)
                        Log("  chain offer: %s '%s' info %s owner %s opens via talks %s - take marker",
                            pQuest->GetName().GetText(), Narrow(LocString(pQuest->GetLogTopic().GetID().GetText())).c_str(),
                            c.pInfo->GetName().GetText(), c.pInfo->GetOwner().GetText(), strLead.c_str());
                    AddEntry(pQuest, c.pInfo, EKind_Take);
                    break; // one marker per quest is enough
                }
            continue;
        }
        if (iStatus != gEQuestStatus_Running && iStatus != gEQuestStatus_Success)
            continue;
        auto itT = mapTurnIn.find(strKey);
        if (itT == mapTurnIn.end())
            continue;
        // Status Success = solved (in the game's log, XP given). Only a Delivery / PartDelivery talk of a running
        // quest turns it in; Success-condition talks (10) come after the quest. Permanent infos are menus (smelting,
        // trade) - only a permanent PartDelivery is a real repeated turn-in.
        std::vector<gCInfo_PS *> arrOpen, arrAvail;
        for (SCand const &c : itT->second)
        {
            GEBool bPerm = c.pInfo->GetPermanent();
            if (bPerm ? c.iCond != gEInfoCondType_PartDelivery : c.pInfo->GetInfoGiven())
                continue;
            if (iStatus == gEQuestStatus_Success && c.iCond != gEInfoCondType_Success)
                continue;
            arrOpen.push_back(c.pInfo);
            if (Reachable(c.pInfo))
                arrAvail.push_back(c.pInfo);
            else if (bLogTargets && iHiddenLogs < 40 && SafeIsAvailable(c.pInfo) == 1)
            {
                ++iHiddenLogs;
                Log("  hidden (parent branch not available):");
                LogReadyInfo(pQuest, c.pInfo, iStatus);
            }
        }
        if (iStatus == gEQuestStatus_Success)
        {
            for (gCInfo_PS *p : arrAvail)
            {
                int iInfoType = static_cast<int>(static_cast<gEInfoType>(p->GetType()));
                if (!qml::AfterQuestTalkShown(iInfoType))
                {
                    if (bLogTargets)
                        Log("  after quest: %s info %s owner %s is a menu (type %d) - its own talks decide, no marker",
                            pQuest->GetName().GetText(), p->GetName().GetText(), p->GetOwner().GetText(), iInfoType);
                    continue;
                }
                if (bLogTargets)
                {
                    LogReadyInfo(pQuest, p, iStatus);
                    SafeLogItemTalk(p, ""); // 1.12.2: what the talk after the quest does (all commands but Say)
                }
                AddEntry(pQuest, p, EKind_Blocked);
            }
            continue;
        }
        GEBool bReady = GEFalse;
        int iQuestType = static_cast<int>(static_cast<gEQuestType>(pQuest->GetType()));
        for (gCInfo_PS *p : arrAvail)
        {
            int iCond = static_cast<int>(static_cast<gEInfoCondType>(p->GetConditionType()));
            if (iCond != gEInfoCondType_Delivery && iCond != gEInfoCondType_PartDelivery)
                continue;
            char strCmds[400];
            int iCloses = SafeScriptClosesQuest(p, pQuest->GetName().GetText(), strCmds, sizeof(strCmds));
            if (bLogTargets)
            {
                LogReadyInfo(pQuest, p, iStatus);
                Log("    script (closes %d):%s", iCloses, strCmds);
            }
            // 1.6.0 required CloseQuest here: wrong - no turn-in talk has it (1.6.0 log: ready 8 -> 2); the engine closes
            // the quest when a Delivery talk is chosen. The script is only logged.
            (void)iCloses;
            (void)iQuestType;
            size_t uBefore = g_arrEntries.size();
            AddEntry(pQuest, p, EKind_Ready);
            bReady = bReady || g_arrEntries.size() > uBefore;
        }
        if (bReady)
            continue;
        for (gCInfo_PS *p : arrOpen)
            arrLaterTurnIns.push_back({pQuest, p}); // 1.13.28: added after talks and targets
    }

    std::vector<std::pair<std::string, std::wstring>> arrWanted;
    AddWantedItems(bLogTargets || !a_bQuiet, &arrWanted);
    Lap("quests");
    // 1.13.19: wanted items handed out in talks (Kerth gives a pure ore bar after freeing Nordmar): the NPC, grey
    // note when the talk is not in his menu yet
    for (auto const &w : arrWanted)
    {
        int iFound = 0;
        // 1.13.38: only the talks that hand out this item (index read once), not every talk's script again
        static std::vector<gCInfo_PS *> const s_arrNone;
        auto itIdx = g_mapNpcGivesIdx.find(Lower(w.first.c_str()));
        for (gCInfo_PS *pInfo : itIdx != g_mapNpcGivesIdx.end() ? itIdx->second : s_arrNone)
        {
            if (!pInfo || !qml::TalkSourceShown(pInfo->GetInfoGiven() != GEFalse, pInfo->GetPermanent() != GEFalse))
                continue;
            std::string strOwner = Lower(pInfo->GetOwner().GetText());
            if (strOwner.empty() || strOwner == "world_mcp" || strOwner == "pc_hero")
                continue;
            bool bNow = Reachable(pInfo) != GEFalse;
            std::string strKey = "find:" + Lower(w.first.c_str());
            bool bDup = false;
            for (SEntry const &e : g_arrEntries)
                bDup = bDup || (e.strQuestKey == strKey && e.strNpcId == strOwner);
            size_t uBefore = g_arrEntries.size();
            int r = bDup ? 0 : AddEntity(nullptr, pInfo->GetOwner(), EKind_Target);
            if (g_arrEntries.size() > uBefore)
            {
                ++iFound;
                SEntry &e = g_arrEntries.back();
                e.strQuest = L"Найти: " + w.second;
                e.strQuestKey = strKey;
                e.strRegion = L"Ищу предметы";
                e.strRegionKey = "find";
                e.uXP = 0;
                e.strAction = qml::TalkSourceAction(std::wstring(), e.strNpc, bNow); // 1.13.20: the title names the item
                e.iTgt = qml::ETI_Talk;
                e.bLater = qml::TalkSourceLater(bNow); // 1.13.43: grey hourglass until the talk opens
            }
            if (bLogTargets || !a_bQuiet)
                Log("  find talk: %s from %s (info %s, quest %s) %s: %s", w.first.c_str(), pInfo->GetOwner().GetText(),
                    pInfo->GetName().GetText(), pInfo->GetQuest().GetText(), bNow ? "available now" : "not yet",
                    bDup ? "already listed" : g_arrEntries.size() > uBefore ? "shown" : ("not found " + std::to_string(r)).c_str());
        }
        (void)iFound;
    }

    Lap("find talks");
    // 1.11.0 diag: running quests that got no marker at all (report: mod quest "Старое знакомство" not on the map)
    // 1.13.21 diag: every quest with its journal name and status, written on each map open to QuestMarkers.quests.txt
    // (the names live only in the packed string tables: "Кирка для старателя" -> which quest key?)
    if (!a_bQuiet)
    {
        std::FILE *fq = nullptr;
        if (!fopen_s(&fq, "QuestMarkers.quests.txt", "wb") && fq)
        {
            std::fputs("\xEF\xBB\xBF# name<TAB>status (0 open, 1 running, 2 success, 3 failed, 4 obsolete, 5 cancelled, 6 lost, 7 won)<TAB>type<TAB>folder<TAB>journal name\n", fq);
            for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
            {
                gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(arrQuests[i]);
                if (!pQuest)
                    continue;
                std::fprintf(fq, "%s\t%d\t%d\t%s\t%s\n", pQuest->GetName().GetText(),
                             static_cast<int>(static_cast<gEQuestStatus>(pQuest->GetStatus())),
                             static_cast<int>(static_cast<gEQuestType>(pQuest->GetType())), pQuest->GetFolder().GetText(),
                             Narrow(LocString(pQuest->GetLogTopic().GetID().GetText())).c_str());
            }
            std::fclose(fq);
        }
    }
    static int s_iUnmarkedScans = 0;
    if (!a_bQuiet && s_iUnmarkedScans++ < 1)
    {
        std::set<std::string> setKeys;
        for (SEntry const &e : g_arrEntries)
            setKeys.insert(e.strQuestKey);
        int iLogs = 0;
        for (GEInt i = 0; i < arrQuests.GetCount() && iLogs < 120; ++i)
        {
            gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(arrQuests[i]);
            if (!pQuest || static_cast<int>(static_cast<gEQuestStatus>(pQuest->GetStatus())) != gEQuestStatus_Running)
                continue;
            if (setKeys.count(Lower(pQuest->GetName().GetText())))
                continue;
            ++iLogs;
            Log("  unmarked: %s '%s' type %d folder %s", pQuest->GetName().GetText(),
                Narrow(LocString(pQuest->GetLogTopic().GetID().GetText())).c_str(),
                static_cast<int>(static_cast<gEQuestType>(pQuest->GetType())), pQuest->GetFolder().GetText());
        }
    }

    // talks without a quest in which the player hands over an item he has (1.10.0: blessed fire cups for 12 knights -
    // plain talks, so the map knew nothing of them). Available = the conditions (having the item) are met now.
    {
        int iGiveLogs = 0;
        for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
        {
            gCInfo_PS *pInfo = arrInfos[i];
            if (!pInfo || pInfo->GetInfoGiven())
                continue;
            char const *strQuest = pInfo->GetQuest().GetText();
            if (strQuest && *strQuest)
                continue; // quest talks: handled above
            std::string strOwner = Lower(pInfo->GetOwner().GetText());
            if (strOwner.empty() || strOwner == "world_mcp" || strOwner == "pc_hero")
                continue;
            char strItem[96];
            int iXP = 0;
            if (!SafeGivenItem(pInfo, strItem, sizeof(strItem), &iXP))
                continue;
            if (!Reachable(pInfo))
                continue;
            if (SafePlayerHas(strItem) != 1)
                continue; // only what is in the bag now
            if (!qml::GiveTalkShown(pInfo->GetPermanent() != GEFalse))
            {
                if (bLogTargets && iGiveLogs++ < 40)
                    Log("  give: %s to %s (info %s) repeatable - a trade, not listed", strItem,
                        pInfo->GetOwner().GetText(), pInfo->GetName().GetText());
                continue;
            }
            std::string strKey = qml::GiveKey(Lower(strItem), strOwner);
            std::string strFo = std::string("FO_") + strItem;
            std::wstring strItemName = LocString(strFo.c_str());
            if (strItemName.empty() || strItemName == Widen(strFo.c_str()))
                strItemName = Widen(strItem);
            bCString strOwnerName = pInfo->GetOwner();
            bool bDup = false;
            for (SEntry const &e : g_arrEntries)
                bDup = bDup || (e.strQuestKey == strKey && e.strNpcId == strOwner);
            if (bDup)
                continue;
            size_t uBefore = g_arrEntries.size();
            int r = AddEntity(nullptr, strOwnerName, EKind_Ready);
            (void)r;
            if (g_arrEntries.size() > uBefore)
            {
                SEntry &e = g_arrEntries.back();
                e.strQuest = e.strNpc; // the row is the NPC: one click = only him (1.10.0)
                e.strQuestKey = strKey;
                e.strRegion = L"Отдать вещи";
                e.strRegionKey = "give";
                e.uXP = static_cast<GEU32>(std::max(0, iXP));
                e.strAction = qml::GiveAction(strItemName);
            }
            if (bLogTargets && iGiveLogs++ < 40)
                Log("  give: %s gives %s to %s (info %s, %d XP): %s", "player", strItem, pInfo->GetOwner().GetText(),
                    pInfo->GetName().GetText(), iXP, g_arrEntries.size() > uBefore ? "shown" : "not found");
        }
    }

    Lap("diag");
    // talks about running quests (condition Running): someone to talk to about it - 1.6.2: an extra NPC (added by a
    // mod) for Sinikar's quest was not marked. Yellow, only when the talk is in the dialog menu now.
    int iTalkLogs = 0;
    std::vector<std::pair<gCQuest_PS *, gCInfo_PS *>> arrDoneTalks; // 1.13.15: added after everything else
    std::vector<std::pair<gCQuest_PS *, gCInfo_PS *>> arrNeedItems; // 1.13.30: talks waiting for items
    std::set<std::string> setReachTalk; // 1.13.34: "quest|owner" with a talk available now
    for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
    {
        gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(arrQuests[i]);
        if (!pQuest || static_cast<int>(static_cast<gEQuestStatus>(pQuest->GetStatus())) != gEQuestStatus_Running)
            continue;
        std::string strKeyQ = Lower(pQuest->GetName().GetText());
        // 1.13.9: ordinary talks (cond General) of a running quest are its next steps too - Stefan's troll quest
        // (NPC_Hunter_Help_01, mod): "buy a beer barrel" from the Montera barkeeper / Flint are General talks
        for (int iSrc = 0; iSrc < 2; ++iSrc)
        {
            auto &map = iSrc == 0 ? mapTalk : mapGeneral;
            auto it = map.find(strKeyQ);
            if (it == map.end())
                continue;
            for (SCand const &c : it->second)
            {
                bool bGiven = !c.pInfo->GetPermanent() && c.pInfo->GetInfoGiven();
                bool bReach = !bGiven && Reachable(c.pInfo);
                if (bReach && TalkItemsMissing(c.pInfo)) // 1.13.46: Vogred_04 - "available" without the fur
                {
                    bReach = false;
                    if (!a_bQuiet)
                        Log("  talk waits for its items although available: quest %s info %s owner %s",
                            pQuest->GetName().GetText(), c.pInfo->GetName().GetText(), c.pInfo->GetOwner().GetText());
                }
                if (bGiven)
                    arrDoneTalks.push_back({pQuest, c.pInfo});
                // 1.13.12 diag: why a talk of a FOCUSED quest has no marker (Reto_FreeMine helpers: Lisk, Grim, Mort ...)
                if (!bReach && !a_bQuiet && g_setFocus.count(strKeyQ))
                {
                    static std::set<std::string> s_setSkipLogged;
                    std::string strK = Lower(c.pInfo->GetName().GetText()) + (bGiven ? "|g" : "|u");
                    if (s_setSkipLogged.size() < 400 && s_setSkipLogged.insert(strK).second)
                    {
                        Log("  focus talk skipped (%s): quest %s info %s owner %s", bGiven ? "already chosen" : "not available",
                            pQuest->GetName().GetText(), c.pInfo->GetName().GetText(), c.pInfo->GetOwner().GetText());
                        if (!bGiven)
                            LogReadyInfo(pQuest, c.pInfo, gEQuestStatus_Running);
                    }
                }
                if (qml::CondItemsSearched(bReach, bGiven, 1))
                    arrNeedItems.push_back({pQuest, c.pInfo});
                if (!bReach)
                    continue;
                setReachTalk.insert(strKeyQ + "|" + Lower(c.pInfo->GetOwner().GetText()));
                // 1.13.22: the player hands over an item here - where to bring it (purple target)
                char strGive[96];
                int iGiveXP = 0;
                bool bGives = SafeGivenItem(c.pInfo, strGive, sizeof(strGive), &iGiveXP) != GEFalse;
                // 1.13.27: the quest giver = owner of an offer talk (Open / Activator) of this quest
                bool bGiver = false;
                {
                    std::string strOwnerL = Lower(c.pInfo->GetOwner().GetText());
                    auto itGv = mapGive.find(strKeyQ);
                    if (itGv != mapGive.end())
                        for (SCand const &g : itGv->second)
                            if ((g.iCond == gEInfoCondType_Open || g.iCond == gEInfoCondType_Activator) &&
                                Lower(g.pInfo->GetOwner().GetText()) == strOwnerL)
                                bGiver = true;
                    if (itGv == mapGive.end())
                        bGiver = true; // no offer talk known: keep the old look
                }
                int iKind = qml::RunningTalkKind(bGives, bGiver);
                size_t uBefore = g_arrEntries.size();
                int r = AddEntity(pQuest, c.pInfo->GetOwner(), iKind);
                if (!bGives && iKind == EKind_Target && g_arrEntries.size() > uBefore)
                {
                    SEntry &e = g_arrEntries.back();
                    e.strAction = L"поговорить с " + e.strNpc;
                    e.iTgt = qml::ETI_Talk;
                }
                if (bGives && g_arrEntries.size() > uBefore)
                {
                    std::string strFo = std::string("FO_") + strGive;
                    std::wstring strItemName = LocString(strFo.c_str());
                    if (strItemName.empty() || strItemName == Widen(strFo.c_str()))
                        strItemName = Widen(strGive);
                    SEntry &e = g_arrEntries.back();
                    e.strAction = qml::DeliverAction(strItemName, e.strNpc);
                    e.iTgt = qml::ETI_Item;
                }
                if (bLogTargets && iTalkLogs < 120)
                {
                    static char const *const s_arrTalk[] = {"shown", "NOT FOUND", "dead", "no name", "-", "switched off"};
                    ++iTalkLogs;
                    Log("  %s: quest %s info %s owner %s (%s)%s%s", iSrc == 0 ? "talk" : "general talk",
                        pQuest->GetName().GetText(), c.pInfo->GetName().GetText(), c.pInfo->GetOwner().GetText(),
                        s_arrTalk[r], bGives ? " - hand over " : "", bGives ? strGive : "");
                }
                // 1.13.44 diag: a marked talk of a focused quest that the game does not offer (Vogred_04) - its conditions
                if (!a_bQuiet && g_setFocus.count(strKeyQ))
                {
                    static std::set<std::string> s_setShownLogged;
                    if (s_setShownLogged.size() < 200 && s_setShownLogged.insert(Lower(c.pInfo->GetName().GetText())).second)
                        LogReadyInfo(pQuest, c.pInfo, gEQuestStatus_Running);
                }
            }
        }
    }

    Lap("running talks");
    // talks without a quest that open after a talk of a running quest (ConditionPlayerKnows names it): 1.6.5 - a
    // mod-added NPC for Sinikar's "Подмога" was not marked and his talk wrote nothing to the log (SuppressLog).
    {
        std::unordered_map<std::string, gCQuest_PS *> mapRunning, mapInfoQuest; // quest / info name -> running quest
        for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
        {
            gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(arrQuests[i]);
            if (pQuest && static_cast<int>(static_cast<gEQuestStatus>(pQuest->GetStatus())) == gEQuestStatus_Running)
                mapRunning[Lower(pQuest->GetName().GetText())] = pQuest;
        }
        for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
        {
            gCInfo_PS *pInfo = arrInfos[i];
            if (!pInfo)
                continue;
            char const *strQuest = pInfo->GetQuest().GetText();
            if (!strQuest || !*strQuest)
                continue;
            auto it = mapRunning.find(Lower(strQuest));
            if (it != mapRunning.end())
                mapInfoQuest[Lower(pInfo->GetName().GetText())] = it->second;
        }
        int iLinkLogs = 0;
        for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
        {
            gCInfo_PS *pInfo = arrInfos[i];
            if (!pInfo)
                continue;
            char const *strQuest = pInfo->GetQuest().GetText();
            if (strQuest && *strQuest)
                continue;
            std::string strOwner = Lower(pInfo->GetOwner().GetText());
            if (strOwner.empty() || strOwner == "world_mcp" || strOwner == "pc_hero")
                continue;
            if (pInfo->GetInfoGiven() && !pInfo->GetPermanent())
                continue;
            gCQuest_PS *pQuest = nullptr;
            std::string strKnows;
            char arrKnows[8][96];
            int iKnows = SafePlayerKnows(pInfo, arrKnows, 8);
            for (int k = 0; k < iKnows && !pQuest; ++k)
            {
                auto itQ = mapInfoQuest.find(Lower(arrKnows[k]));
                if (itQ != mapInfoQuest.end())
                    pQuest = itQ->second, strKnows = arrKnows[k];
            }
            // 1.6.6 also called IsAvailable on every such talk for a diagnostic: 3 exceptions per opening (20 switch
            // IsAvailable off for the session), so only linked talks are checked
            if (!pQuest)
                continue;
            if (!Reachable(pInfo))
                continue;
            int r = AddEntity(pQuest, pInfo->GetOwner(), EKind_Running);
            if (bLogTargets && iLinkLogs < 60)
            {
                static char const *const s_arrLink[] = {"shown", "NOT FOUND", "dead", "no name", "-", "switched off"};
                ++iLinkLogs;
                Log("  linked talk: quest %s info %s owner %s after %s (%s)", pQuest->GetName().GetText(),
                    pInfo->GetName().GetText(), pInfo->GetOwner().GetText(), strKnows.c_str(), s_arrLink[r]);
            }
        }
    }

    Lap("linked talks");
    // targets last: an NPC that is already shown for this quest (to report to) keeps that marker
    for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
    {
        gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(arrQuests[i]);
        if (pQuest && static_cast<int>(static_cast<gEQuestStatus>(pQuest->GetStatus())) == gEQuestStatus_Running)
            AddTargets(pQuest);
    }

    Lap("targets");
    // 1.13.30: items a talk of a running quest needs (Senyinda wants 5 calendula for the camel's decoction) - where
    // they lie / who has them, under that quest
    {
        std::set<std::string> setDone;
        for (auto const &n : arrNeedItems)
        {
            char arrItems[4][96];
            int iItems = SafeCondItems(n.second, arrItems);
            if (!qml::CondItemsSearched(false, false, iItems))
                continue;
            std::wstring strQuest = LocString(n.first->GetLogTopic().GetID().GetText());
            if (strQuest.empty())
                strQuest = Widen(n.first->GetName().GetText());
            std::string strQuestKey = Lower(n.first->GetName().GetText());
            std::string strRegionKey;
            std::wstring strRegion = RegionName(n.first->GetFolder().GetText(), strRegionKey);
            std::wstring strGive; // 1.13.32: "Пустынная календула 2/5" for the hand-over step
            for (int k = 0; k < iItems; ++k)
            {
                int iNeed = SafeGiveAmount(n.second, arrItems[k]);
                int iHave = SafePlayerCount(arrItems[k]);
                if (!qml::ItemKnown(iHave))
                    continue; // 1.13.33: no such item in the game (Grok's stones _03.._40)
                std::wstring strItem;
                {
                    std::string strFo = std::string("FO_") + arrItems[k];
                    strItem = LocString(strFo.c_str());
                    if (strItem.empty() || strItem == Widen(strFo.c_str()))
                        strItem = Widen(arrItems[k]);
                }
                if (!strGive.empty())
                    strGive += L", ";
                strGive += strItem + L" " + qml::CountText(iHave, iNeed);
                if (qml::Collected(iHave, iNeed))
                    continue; // step 1 done: only the hand-over step is left
                if (!setDone.insert(strQuestKey + "|" + Lower(arrItems[k])).second)
                    continue;
                int iAll = 0, iLying = 0, iShown = 0;
                size_t uBefore = g_arrEntries.size();
                int r = AddItemSearch(arrItems[k], strQuest, strQuestKey, strRegion, strRegionKey, 0,
                                      bLogTargets || !a_bQuiet, &strItem, &iAll, &iLying, &iShown);
                for (size_t u = uBefore; u < g_arrEntries.size(); ++u)
                    g_arrEntries[u].strAction = qml::CollectAction(g_arrEntries[u].strAction, strItem, iHave, iNeed);
                // 1.13.47: nowhere to collect it - the creature the talk names (Vogred: Deer_White) drops it
                if (g_arrEntries.size() == uBefore)
                {
                    char arrNpcs[4][96];
                    int iNpcs = SafeCondNpcs(n.second, arrNpcs);
                    for (int j = 0; j < iNpcs; ++j)
                    {
                        bool bTalks = mapOwnerInfos.count(Lower(arrNpcs[j])) != 0;
                        int rk = -1;
                        if (qml::CondNpcIsSource(static_cast<int>(g_arrEntries.size() - uBefore), bTalks))
                        {
                            size_t uB = g_arrEntries.size();
                            rk = AddEntity(n.first, bCString(arrNpcs[j]), EKind_Target);
                            if (g_arrEntries.size() > uB)
                            {
                                SEntry &e = g_arrEntries.back();
                                e.strAction = qml::CondNpcAction(e.strNpc, strItem);
                                e.iTgt = qml::ETI_Kill;
                            }
                        }
                        if (!a_bQuiet)
                            Log("  talk item source: %s %s - %s", arrItems[k], arrNpcs[j],
                                bTalks ? "has talks, not a source" : rk == 0 ? "kill target shown"
                                                                         : ("not shown " + std::to_string(rk)).c_str());
                    }
                }
                static int s_iNeedLogs = 0;
                if (!a_bQuiet && s_iNeedLogs++ < 60)
                    Log("  talk needs items: %s info %s owner %s: %s '%s' have %d need %d, %d in the scene, %d lying, "
                        "%d entries",
                        n.first->GetName().GetText(), n.second->GetName().GetText(), n.second->GetOwner().GetText(),
                        arrItems[k], Narrow(strItem).c_str(), iHave, iNeed, iAll, iLying, r);
            }
            // step 2: whom to bring them to - grey until the talk is available
            std::string strOwnerKey = Lower(n.second->GetOwner().GetText());
            bool bReachOwner = setReachTalk.count(strQuestKey + "|" + strOwnerKey) != 0;
            if (!strGive.empty() && !bReachOwner)
            {
                // 1.13.34: already a purple target ("найти и поговорить с Койлек") - turn it into the grey step
                for (SEntry &e : g_arrEntries)
                    if (e.strQuestKey == strQuestKey && Lower(e.strEntity.c_str()) == strOwnerKey &&
                        qml::TargetWaitsForItems(e.iKind == EKind_Target, e.bLater || e.bDone, bReachOwner) &&
                        setDone.insert(strQuestKey + "|give|" + strOwnerKey).second)
                    {
                        e.bLater = true;
                        e.iTgt = qml::ETI_Item;
                        e.uXP = 0;
                        e.strAction = qml::LaterGiveAction(strGive, e.strNpc);
                        --g_arrKindCount[EKind_Target];
                        if (!a_bQuiet)
                            Log("  target waits for items: %s %s -> '%s'", n.first->GetName().GetText(),
                                n.second->GetOwner().GetText(), Narrow(e.strAction).c_str());
                    }
            }
            if (!strGive.empty() && setDone.insert(strQuestKey + "|give|" + strOwnerKey).second)
            {
                size_t uBefore = g_arrEntries.size();
                AddEntity(n.first, n.second->GetOwner(), EKind_Target);
                if (g_arrEntries.size() > uBefore)
                {
                    SEntry &e = g_arrEntries.back();
                    e.bLater = true;
                    e.iTgt = qml::ETI_Item;
                    e.uXP = 0;
                    e.strAction = qml::LaterGiveAction(strGive, e.strNpc);
                    --g_arrKindCount[EKind_Target];
                }
            }
        }
    }

    Lap("need items");
    // 1.13.28: turn-ins not available yet - "потом: вернуться к", after talks and targets (Lavia's escort target and
    // her live talk used to be hidden by her turn-in after the quest: one entry per quest and NPC)
    for (auto const &l : arrLaterTurnIns)
    {
        size_t uBefore = g_arrEntries.size();
        AddEntry(l.first, l.second, EKind_Running);
        if (g_arrEntries.size() > uBefore)
            g_arrEntries.back().strAction = qml::LaterTurnInAction(g_arrEntries.back().strNpc);
    }

    // 1.13.15: talks of running quests the player already had - grey "уже поговорил", only for the quest in focus.
    // Last, so an NPC with a live entry of the quest keeps it (AddEntity adds one entry per quest and NPC).
    int iDone = 0;
    for (auto const &d : arrDoneTalks)
    {
        size_t uBefore = g_arrEntries.size();
        AddEntity(d.first, d.second->GetOwner(), EKind_Running);
        if (g_arrEntries.size() == uBefore)
            continue;
        SEntry &e = g_arrEntries.back();
        e.bDone = true;
        e.strAction = L"уже поговорил с " + e.strNpc;
        e.uXP = 0;
        --g_arrKindCount[EKind_Running];
        ++iDone;
    }
    if (!a_bQuiet)
        Log("collect: %d already-talked entries (shown only for the quest in focus)", iDone);

    Lap("later/done");
    // 1.13.23: entries of a nameless sub-quest go inside the running quest its talks write to ("Работа на ферме":
    // the three workers are Brant_BringNpc_Worker_01..03); its offers become targets - talk to the worker
    {
        std::unordered_map<std::string, gCQuest_PS *> mapQuestByKey;
        for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
            if (gCQuest_PS *pQ = static_cast<gCQuest_PS *>(arrQuests[i]))
                mapQuestByKey[Lower(pQ->GetName().GetText())] = pQ;
        std::unordered_map<std::string, int> mapMoved; // sub-quest key -> entries moved
        for (SEntry &e : g_arrEntries)
        {
            auto itU = mapUmbrella.find(e.strQuestKey);
            if (itU == mapUmbrella.end())
                continue;
            auto itSub = mapQuestByKey.find(e.strQuestKey);
            auto itTop = mapQuestByKey.find(itU->second);
            if (itSub == mapQuestByKey.end() || itTop == mapQuestByKey.end())
                continue;
            gCQuest_PS *pTop = itTop->second;
            bool bSubTitle = !LocString(itSub->second->GetLogTopic().GetID().GetText()).empty();
            bool bTopRunning =
                static_cast<int>(static_cast<gEQuestStatus>(pTop->GetStatus())) == gEQuestStatus_Running;
            if (!qml::UmbrellaShown(bSubTitle, bTopRunning))
                continue;
            ++mapMoved[e.strQuestKey];
            e.strSubQuestKey = e.strQuestKey; // the daily-cycle check below still needs it
            std::wstring strTop = LocString(pTop->GetLogTopic().GetID().GetText());
            e.strQuest = strTop.empty() ? Widen(pTop->GetName().GetText()) : strTop;
            e.strQuestKey = itU->second;
            e.strRegion = RegionName(pTop->GetFolder().GetText(), e.strRegionKey);
            int iKind = qml::UmbrellaKind(e.iKind);
            if (iKind != e.iKind && !e.bDone)
            {
                --g_arrKindCount[e.iKind];
                ++g_arrKindCount[iKind];
                e.iKind = iKind;
                e.strAction = L"поговорить с " + e.strNpc;
                e.iTgt = qml::ETI_Talk;
            }
        }
        if (!a_bQuiet)
            for (auto const &m : mapMoved)
                Log("  umbrella: %s -> %s (%d entries)", m.first.c_str(), mapUmbrella[m.first].c_str(), m.second);
    }

    // 1.13.50: endless cycles (Gebert's daily duel) - grey "повторяется: ...", not counted in the layers
    {
        std::vector<qml::SQuestEdge> arrEdges;
        for (GEInt i = 0; i < arrInfos.GetCount(); ++i)
        {
            gCInfo_PS *p = arrInfos[i];
            if (!p || !p->GetPermanent())
                continue;
            char const *strQ = p->GetQuest().GetText();
            if (!strQ || !*strQ)
                continue;
            std::string strOwner = Lower(p->GetOwner().GetText());
            if (strOwner.empty() || strOwner == "world_mcp" || strOwner == "pc_hero")
                continue; // world scripts reopen failed quests (town revolutions) - not a daily cycle
            bool bDaily = static_cast<int>(static_cast<gEInfoCondType>(p->GetConditionType())) == gEInfoCondType_Overtime;
            for (std::string const &q : Facts(p).arrStartsQuests)
                arrEdges.push_back({Lower(strQ), q, bDaily});
        }
        std::set<std::string> setRepeat = qml::RepeatQuests(arrEdges);
        std::set<std::string> setLogged;
        for (SEntry &e : g_arrEntries)
        {
            std::string strCycle = qml::RepeatCycleKey(setRepeat, e.strQuestKey, e.strSubQuestKey); // 1.13.52
            if (e.bDone || e.bLater || strCycle.empty())
                continue;
            e.bLater = true;
            if (e.iKind >= 0 && e.iKind < EKind_Count)
                --g_arrKindCount[e.iKind];
            e.strAction = qml::RepeatAction(e.strAction.empty() ? L"поговорить с " + e.strNpc : e.strAction);
            if (!a_bQuiet && setLogged.insert(strCycle).second)
                Log("  repeat: %s - daily cycle of permanent talks, grey '%s'", strCycle.c_str(),
                    Narrow(e.strAction).c_str());
        }
    }

    g_arrInvEntities.clear(); // pointers are valid during this Collect only
    UpdateQueryQuests();

    // 1.13.31: the type of every entry (legend type rows filter all quests)
    {
        std::unordered_map<std::string, int> mapQType;
        for (GEInt i = 0; i < arrQuests.GetCount(); ++i)
        {
            gCQuest_PS *pQ = static_cast<gCQuest_PS *>(arrQuests[i]);
            if (pQ)
                mapQType[Lower(pQ->GetName().GetText())] = static_cast<int>(static_cast<gEQuestType>(pQ->GetType()));
        }
        for (SEntry &e : g_arrEntries)
        {
            if (e.iKind == EKind_Target)
                e.iType = e.iTgt;
            else if (e.strQuestKey.compare(0, 5, "find:") == 0)
                e.iType = qml::ETI_Item;
            else
            {
                auto it = mapQType.find(e.strQuestKey);
                e.iType = it != mapQType.end() ? qml::EntryType(false, e.iTgt, it->second) : qml::ETI_Generic;
            }
        }
    }

    Lap("umbrella/types");
    // 1.13.30: an entity without a place (enclave MoraSul at 0 0 0 = the middle of the map): the middle of the NPCs
    // of the region of that name; none - not on the map
    {
        std::map<std::string, std::pair<std::vector<float>, std::vector<float>>> mapRegionPos;
        for (SEntry const &e : g_arrEntries)
            if (!qml::NoPosition(e.fX, e.fY, e.fZ))
            {
                auto &p = mapRegionPos[e.strRegionKey];
                p.first.push_back(e.fX);
                p.second.push_back(e.fZ);
            }
        for (SEntry &e : g_arrEntries)
        {
            if (!qml::NoPosition(e.fX, e.fY, e.fZ))
                continue;
            std::string strKey = Lower(e.strEntity.c_str());
            auto it = mapRegionPos.find(strKey);
            if (it == mapRegionPos.end())
                it = mapRegionPos.find(Lower(e.strNpcId.c_str()));
            if (it != mapRegionPos.end())
            {
                e.fX = qml::Median(it->second.first);
                e.fZ = qml::Median(it->second.second);
                e.fY = 1.0f; // placed: the world refresh keeps it
            }
            if (!a_bQuiet)
                Log("  no position: %s (%s) %s", e.strEntity.c_str(), e.strQuestKey.c_str(),
                    it != mapRegionPos.end() ? "-> middle of its region" : "- no region of that name, not shown");
        }
        // 1.13.31: still nowhere (TR_CounterNPC, a helper of the skill talks) - not on the map
        size_t uOld = g_arrEntries.size();
        for (SEntry const &e : g_arrEntries)
            if (qml::NoPosition(e.fX, e.fY, e.fZ) && e.iKind >= 0 && e.iKind < EKind_Count && !e.bDone && !e.bLater)
                --g_arrKindCount[e.iKind];
        g_arrEntries.erase(std::remove_if(g_arrEntries.begin(), g_arrEntries.end(),
                                          [](SEntry const &e) { return qml::NoPosition(e.fX, e.fY, e.fZ); }),
                           g_arrEntries.end());
        (void)uOld;
    }

    // markers per NPC
    std::unordered_map<std::string, int> mapMarker;
    for (int i = 0; i < static_cast<int>(g_arrEntries.size()); ++i)
    {
        SEntry const &e = g_arrEntries[i];
        auto it = mapMarker.find(e.strNpcId);
        if (it == mapMarker.end())
        {
            SNpcMarker m;
            m.strNpcId = e.strNpcId;
            m.fX = e.fX;
            m.fY = e.fY;
            m.fZ = e.fZ;
            m.strEntity = e.strEntity;
            m.bDisabled = setDisabled.count(e.strNpcId) != 0;
            m.iKind = e.iKind;
            g_arrMarkers.push_back(m);
            it = mapMarker.emplace(e.strNpcId, static_cast<int>(g_arrMarkers.size()) - 1).first;
        }
        SNpcMarker &m = g_arrMarkers[it->second];
        m.arrEntries.push_back(i);
        m.iKind = std::min(m.iKind, e.iKind);
    }

    Lap("no-pos/markers");
    ::QueryPerformanceCounter(&tEnd);
    ::QueryPerformanceFrequency(&tFreq);
    // in the world (every 30 s and after each dialogue) only when something changed
    char strCounts[160];
    sprintf_s(strCounts, "ready %d, blocked %d, running %d, targets %d, take %d; %u NPCs", g_arrKindCount[EKind_Ready],
              g_arrKindCount[EKind_Blocked], g_arrKindCount[EKind_Running], g_arrKindCount[EKind_Target],
              g_arrKindCount[EKind_Take], static_cast<unsigned>(g_arrMarkers.size()));
    static char s_strLastCounts[160] = "";
    if (!a_bQuiet || lstrcmpA(strCounts, s_strLastCounts))
        Log("collect%s: %s; %.1f ms; exceptions %u", a_bQuiet ? " (world)" : "", strCounts,
            1000.0 * (tEnd.QuadPart - tStart.QuadPart) / tFreq.QuadPart, g_uExceptions);
    {
        // 1.13.37: profile - every map open, world collections for the first 60 and the slow ones (> 100 ms)
        static int s_iProfiles = 0;
        double fTotal = 1000.0 * (tEnd.QuadPart - tStart.QuadPart) / tFreq.QuadPart;
        if (s_iProfiles < 400 && (!a_bQuiet || s_iProfiles < 60 || fTotal > 100.0))
        {
            ++s_iProfiles;
            Log("  profile%s %.1f ms: %s; IsAvailable %u calls %.1f ms", a_bQuiet ? " (world)" : "", fTotal,
                qml::LapsText(arrLaps, fTotal).c_str(), g_uAvailCalls, 1000.0 * g_llAvailTicks / tFreq.QuadPart);
        }
    }
    lstrcpynA(s_strLastCounts, strCounts, sizeof(s_strLastCounts));
    std::memset(g_arrTgtCount, 0, sizeof(g_arrTgtCount));
    for (SEntry const &e : g_arrEntries)
        if (e.iKind == EKind_Target && e.iTgt >= 0 && e.iTgt < qml::ETI_Count)
            ++g_arrTgtCount[e.iTgt];
    if (!a_bQuiet)
    {
        static char const *const s_arrIcon[qml::ETI_Count] = {"other", "kill", "fight", "drive", "escort", "place",
                                                              "talk",  "item", "plunder", "free", "spell"};
        int const *arrIcons = g_arrTgtCount;
        std::string strIcons;
        for (int i = 0; i < qml::ETI_Count; ++i)
            if (arrIcons[i])
                strIcons += std::string(" ") + s_arrIcon[i] + " " + std::to_string(arrIcons[i]);
        Log("collect: target icons:%s", strIcons.empty() ? " none" : strIcons.c_str());
    }
    static int s_iDumps = 0;
    if (!a_bQuiet && s_iDumps++ < 3)
        for (SEntry const &e : g_arrEntries)
            if (e.iKind == EKind_Ready)
                Log("  ready: %s | %s | %s | %u XP | (%.0f, %.0f)", Narrow(e.strQuest).c_str(), Narrow(e.strNpc).c_str(),
                    Narrow(e.strRegion).c_str(), e.uXP, e.fX, e.fZ);
}

// --- view ----------------------------------------------------------------------------------------------------------

GEBool g_bOpen = GEFalse;
int g_iPrevChildren = 0; // child windows painted in the previous frame
GEBool g_bActive = GEFalse;
int g_iPaintExceptions = 0; // exceptions in a row; cleared by a normal close or 600 clean frames
GEU32 g_uCleanFrames = 0;

GEFloat g_fZoom = 1.0f;
GEFloat g_fCenterU = 0.5f, g_fCenterV = 0.5f;
int g_iScroll = 0; // first list line shown

// screen layout of the current frame
struct SLayout
{
    int iW, iH;            // screen
    int iPanelW;           // list panel on the left
    GEFloat fBaseW, fBaseH; // map size at zoom 1
    GEFloat fLeft, fTop, fMapW, fMapH;
    int iLineH, iHeadH;
    int iListTop, iListBottom;
    int iLegendTop;
    int iLegendIconRows; // rows of target icons under the "targets" line (1.12.0)
    int iBtnL, iBtnT, iBtnR, iBtnB; // "collapse / expand all" in the title
    int iFocusL, iFocusT, iFocusR, iFocusB; // banner "only this quest" (iFocusB < 0: none)
    int iMeL, iMeT, iMeR, iMeB;             // button "to me" (iMeB < 0: none - player position unknown)
    int iSearchT, iSearchB;                 // search line under the title (1.10.0)
} g_L = {};

struct SLine // a line of the list
{
    GEBool bHeader;
    std::wstring strText;
    int iEntry; // -1 for headers
    std::string strRegionKey;
    int iBestKind; // headers: best kind of the place (its icon)
};
// places whose state differs from the default (collapsed list: opened places; open list: closed places)
std::set<std::string> g_setToggledPlaces;

// search (1.10.0): quests with an entry whose quest / NPC / action / place has every word of the query
std::wstring g_strQuery;
GEBool g_bTyping = GEFalse; // keys go to the search line
std::set<std::string> g_setQueryQuests;

void UpdateQueryQuests();

GEBool PlaceOpen(std::string const &a_strKey)
{
    if (!g_setFocus.empty() || !g_strQuery.empty())
        return GETrue;
    return g_Settings.bListCollapsed == (g_setToggledPlaces.count(a_strKey) != 0);
}
std::vector<SLine> g_arrLines;
GEBool g_bLinesDirty = GETrue;

// fonts
GEU32 g_uFont = 0, g_uFontBold = 0, g_uFontBig = 0, g_uFontWorld = 0;
int g_iFontMadeFor = 0;

GEU32 MakeFont(int a_iHeight, GEBool a_bBold)
{
    SFFGUIFont Font;
    Font.FaceName = g_Settings.strFontName;
    Font.Height = a_iHeight;
    Font.Width = 0;
    Font.Weight = a_bBold ? FW_BOLD : FW_NORMAL;
    Font.CharSet = RUSSIAN_CHARSET;
    Font.OutPrecision = 0;
    Font.Quality = 0;
    Font.PitchAndFamily = 0;
    Font.Italic = 0;
    return eCGUIModule::GetInstance().GetAdmin().CreateFontA(Font);
}

void EnsureFonts(int a_iScreenH)
{
    int iSize = g_Settings.iFontSize ? g_Settings.iFontSize : std::max(14, std::min(26, a_iScreenH / 60));
    if (g_uFont && g_iFontMadeFor == iSize)
        return;
    g_uFont = MakeFont(iSize, GEFalse);
    g_uFontBold = MakeFont(iSize, GETrue);
    g_uFontBig = MakeFont(iSize + iSize / 3, GETrue);
    g_uFontWorld = MakeFont(std::max(10, iSize * g_Settings.iWorldTextSize / 100), GETrue);
    g_iFontMadeFor = iSize;
    g_bLinesDirty = GETrue;
    Log("font: '%s' %d -> %u %u %u, world %d%% -> %u", g_Settings.strFontName, iSize, g_uFont, g_uFontBold, g_uFontBig,
        g_Settings.iWorldTextSize, g_uFontWorld);
}

void WorldToMap(GEFloat a_fX, GEFloat a_fZ, GEFloat &a_fU, GEFloat &a_fV)
{
    SMapSource const &s = g_pSource ? *g_pSource : g_GameSource;
    a_fU = (a_fX - s.fLeftX) / s.fWidthX;
    a_fV = (s.fTopZ - a_fZ) / s.fHeightZ;
}

void MapToScreen(GEFloat a_fU, GEFloat a_fV, int &a_iX, int &a_iY)
{
    a_iX = static_cast<int>(g_L.fLeft + a_fU * g_L.fMapW);
    a_iY = static_cast<int>(g_L.fTop + a_fV * g_L.fMapH);
}

void ClampView()
{
    g_fZoom = std::max(1.0f, std::min(12.0f, g_fZoom));
    g_fCenterU = std::max(0.0f, std::min(1.0f, g_fCenterU));
    g_fCenterV = std::max(0.0f, std::min(1.0f, g_fCenterV));
}

void Layout(CFFGFCWnd *a_pDesktop)
{
    bCRect Client;
    a_pDesktop->GetClientRect(Client);
    g_L.iW = Client.GetWidth();
    g_L.iH = Client.GetHeight();
    g_L.iPanelW = std::max(320, std::min(560, g_L.iW * 30 / 100));
    static int s_iLoggedW = 0, s_iLoggedH = 0;
    if (g_L.iW != s_iLoggedW || g_L.iH != s_iLoggedH)
    {
        s_iLoggedW = g_L.iW;
        s_iLoggedH = g_L.iH;
        Log("layout: screen %d x %d, list panel %d", g_L.iW, g_L.iH, g_L.iPanelW);
    }
    GEFloat fAreaW = static_cast<GEFloat>(g_L.iW - g_L.iPanelW), fAreaH = static_cast<GEFloat>(g_L.iH);
    GEFloat fAspect = g_pSource ? g_pSource->fAspect : 1.0f;
    g_L.fBaseW = std::min(fAreaW, fAreaH * fAspect);
    g_L.fBaseH = g_L.fBaseW / fAspect;
    ClampView();
    g_L.fMapW = g_L.fBaseW * g_fZoom;
    g_L.fMapH = g_L.fBaseH * g_fZoom;
    GEFloat fCx = g_L.iPanelW + fAreaW / 2, fCy = fAreaH / 2;
    g_L.fLeft = fCx - g_fCenterU * g_L.fMapW;
    g_L.fTop = fCy - g_fCenterV * g_L.fMapH;
}

// --- list ----------------------------------------------------------------------------------------------------------

int TextWidth(CFFGFCDeviceContext *a_pDC, GEU32 a_uFont, std::wstring const &a_str)
{
    bCRect Rect;
    a_pDC->CalcTextRect(a_uFont, a_str.c_str(), -1, Rect, 0);
    return Rect.GetWidth();
}

std::wstring Fit(CFFGFCDeviceContext *a_pDC, GEU32 a_uFont, std::wstring a_str, int a_iMaxW)
{
    if (TextWidth(a_pDC, a_uFont, a_str) <= a_iMaxW)
        return a_str;
    while (a_str.size() > 4 && TextWidth(a_pDC, a_uFont, a_str + L"…") > a_iMaxW)
        a_str.resize(a_str.size() - 1);
    return a_str + L"…";
}

std::wstring XPText(GEU32 a_uXP)
{
    wchar_t buf[32];
    swprintf_s(buf, L"%u", a_uXP);
    return buf;
}

// layers and target groups (no focus, no search): "only this group" shows that group even with its layer off
GEBool LayerShown(SEntry const &a_Entry)
{
    bool bTarget = a_Entry.iKind == EKind_Target;
    bool bHidden = IsHidden(a_Entry.strQuestKey) != GEFalse;
    if (!qml::HiddenViewShown(bHidden, g_bShowHidden != GEFalse))
        return GEFalse;
    if (bHidden)
        return GETrue; // "show hidden": all of them, whatever the layers say
    (void)bTarget;
    // 1.13.31: the type rows filter every quest (a running kill quest is "убить" too), not only targets
    if (g_iTgtOnly >= 0)
        return qml::TypeShown(a_Entry.iType, 0, g_iTgtOnly);
    return qml::KindShown(a_Entry.iKind, g_Settings.arrShow[a_Entry.iKind] != GEFalse, g_iKindOnly) &&
           qml::TypeShown(a_Entry.iType, g_Settings.uHideTargets, -1);
}

// focused quests with at least one entry on a switched-on layer (1.13.4): those show only such entries
std::set<std::string> g_setFocusLayered;

void UpdateFocusLayered()
{
    g_setFocusLayered.clear();
    if (g_setFocus.empty())
        return;
    for (SEntry const &e : g_arrEntries)
        if (!e.bDone && g_setFocus.count(e.strQuestKey) && LayerShown(e))
            g_setFocusLayered.insert(e.strQuestKey);
}

GEBool FocusEntryShown(SEntry const &a_Entry)
{
    return qml::FocusShown(g_setFocus.count(a_Entry.strQuestKey) != 0, LayerShown(a_Entry) != GEFalse,
                           g_setFocusLayered.count(a_Entry.strQuestKey) != 0) &&
           qml::PinShown(!g_strPinned.empty(), a_Entry.strNpcId == g_strPinned);
}

GEBool Shown(SEntry const &a_Entry)
{
    if (!qml::DoneShown(a_Entry.bDone, g_setFocus.count(a_Entry.strQuestKey) != 0))
        return GEFalse;
    if (a_Entry.bDone) // layers do not hide it; a hidden quest only in the "hidden" view
        return qml::HiddenViewShown(IsHidden(a_Entry.strQuestKey) != GEFalse, g_bShowHidden != GEFalse) &&
               qml::PinShown(!g_strPinned.empty(), a_Entry.strNpcId == g_strPinned);
    if (!g_setFocus.empty())
        return FocusEntryShown(a_Entry);
    if (!g_strQuery.empty() && !g_setQueryQuests.count(a_Entry.strQuestKey))
        return GEFalse;
    return LayerShown(a_Entry);
}

void UpdateQueryQuests()
{
    g_setQueryQuests.clear();
    if (!g_strQuery.empty())
        for (SEntry const &e : g_arrEntries)
            if (qml::SearchMatch(g_strQuery, e.strQuest + L" " + e.strNpc + L" " + e.strAction + L" " + e.strRegion))
                g_setQueryQuests.insert(e.strQuestKey);
    g_bLinesDirty = GETrue;
    g_iScroll = 0;
}

void BuildLines(CFFGFCDeviceContext *a_pDC)
{
    g_arrLines.clear();
    g_bLinesDirty = GEFalse;
    UpdateFocusLayered();
    // regions sorted by distance to the player (nearest NPC of the region)
    std::map<std::string, GEFloat> mapDist;
    for (SEntry const &e : g_arrEntries)
    {
        if (!Shown(e))
            continue;
        GEFloat dx = e.fX - g_fPlayerX, dz = e.fZ - g_fPlayerZ;
        GEFloat d = g_bPlayerPos ? std::sqrt(dx * dx + dz * dz) : 0.0f;
        auto it = mapDist.find(e.strRegionKey);
        if (it == mapDist.end() || d < it->second)
            mapDist[e.strRegionKey] = d;
    }
    std::vector<std::pair<GEFloat, std::string>> arrRegions;
    for (auto const &kv : mapDist)
        arrRegions.push_back({kv.second, kv.first});
    std::sort(arrRegions.begin(), arrRegions.end());

    int iMaxW = g_L.iPanelW - 24;
    for (auto const &r : arrRegions)
    {
        std::vector<int> arr;
        for (int i = 0; i < static_cast<int>(g_arrEntries.size()); ++i)
            if (Shown(g_arrEntries[i]) && g_arrEntries[i].strRegionKey == r.second)
                arr.push_back(i);
        std::sort(arr.begin(), arr.end(), [](int a, int b) {
            SEntry const &x = g_arrEntries[a], &y = g_arrEntries[b];
            if (x.iKind != y.iKind)
                return x.iKind < y.iKind;
            return x.uXP > y.uXP;
        });
        GEBool bOpen = PlaceOpen(r.second);
        SLine h;
        h.bHeader = GETrue;
        wchar_t buf[32];
        swprintf_s(buf, L" (%d)", static_cast<int>(arr.size()));
        h.strText = std::wstring(bOpen ? L"▼ " : L"► ") + g_arrEntries[arr[0]].strRegion + buf;
        h.iEntry = -1;
        h.strRegionKey = r.second;
        h.iBestKind = g_arrEntries[arr[0]].iKind;
        g_arrLines.push_back(h);
        if (!bOpen)
            continue;
        for (int i : arr)
        {
            SEntry const &e = g_arrEntries[i];
            SLine l;
            l.bHeader = GEFalse;
            l.iEntry = i;
            l.strRegionKey = r.second;
            l.iBestKind = e.iKind;
            std::wstring strXP = e.uXP ? L"  +" + XPText(e.uXP) : L"";
            l.strText = Fit(a_pDC, g_uFont, e.strQuest + L" — " + e.strAction + strXP, iMaxW - 22);
            g_arrLines.push_back(l);
        }
    }
}

// --- drawing -------------------------------------------------------------------------------------------------------

bCFloatAlphaColor const g_arrKindColor[EKind_Count] = {
    bCFloatAlphaColor(0.45f, 1.0f, 0.45f, 1.0f), bCFloatAlphaColor(1.0f, 0.7f, 0.25f, 1.0f),
    bCFloatAlphaColor(1.0f, 0.92f, 0.35f, 1.0f), bCFloatAlphaColor(0.9f, 0.55f, 1.0f, 1.0f),
    bCFloatAlphaColor(0.5f, 0.75f, 1.0f, 1.0f)};
wchar_t const *const g_arrTgtName[qml::ETI_Count] = {
    L"прочее",     L"убить",   L"победить", L"прогнать",   L"сопроводить", L"куда идти",
    L"поговорить", L"предмет", L"ограбить", L"освободить", L"заклинание"};
wchar_t const *const g_arrKindName[EKind_Count] = {L"Можно сдать", L"Выполнен, есть разговор после", L"В процессе",
                                                    L"Цели квестов", L"Можно взять"};

void Image(CFFGFCDeviceContext *a_pDC, int a_iImage, int l, int t, int r, int b)
{
    if (!g_arrImages[a_iImage])
        return;
    bCRect Rect(l, t, r, b);
    a_pDC->DrawBitmap(g_arrImages[a_iImage], &Rect, 0, 0.0f);
}

// icon of one entry: targets by what to do (1.12.0), a missing picture falls back to the crosshair
int TargetImage(int a_iTgt)
{
    if (a_iTgt <= qml::ETI_Generic || a_iTgt >= qml::ETI_Count)
        return EImage_Target;
    int i = EImage_TKill + a_iTgt - qml::ETI_Kill;
    return g_arrImages[i] ? i : EImage_Target;
}

int EntryImage(SEntry const &a_Entry)
{
    if (a_Entry.bDone)
        return g_arrImages[EImage_Done] ? EImage_Done : EImage_Running; // a new picture needs a game restart
    if (qml::GreyImage(false, a_Entry.bLater, true, g_arrImages[EImage_Later] != nullptr) == 2)
        return EImage_Later;
    return a_Entry.iKind == EKind_Target ? TargetImage(a_Entry.iTgt) : EImage_Ready + a_Entry.iKind;
}

void Text(CFFGFCDeviceContext *a_pDC, GEU32 a_uFont, std::wstring const &a_str, int x, int y,
          bCFloatAlphaColor const &a_Color)
{
    int w = TextWidth(a_pDC, a_uFont, a_str) + 4, h = g_L.iLineH + 4;
    bCRect Shadow(x + 1, y + 1, x + 1 + w, y + 1 + h);
    a_pDC->DrawTextA(a_uFont, a_str.c_str(), -1, &Shadow, 0, bCFloatAlphaColor(0.0f, 0.0f, 0.0f, 0.9f), nullptr);
    bCRect Rect(x, y, x + w, y + h);
    a_pDC->DrawTextA(a_uFont, a_str.c_str(), -1, &Rect, 0, a_Color, nullptr);
}

// text with a dark outline (world markers: readable on sky, snow and sand)
void OutlinedText(CFFGFCDeviceContext *a_pDC, GEU32 a_uFont, std::wstring const &a_str, int x, int y, int a_iLineH,
                  bCFloatAlphaColor const &a_Color)
{
    int w = TextWidth(a_pDC, a_uFont, a_str) + 4, h = a_iLineH + 4;
    static int const s_arrOff[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    for (auto const &o : s_arrOff)
    {
        bCRect Shadow(x + o[0], y + o[1], x + o[0] + w, y + o[1] + h);
        a_pDC->DrawTextA(a_uFont, a_str.c_str(), -1, &Shadow, 0, bCFloatAlphaColor(0.0f, 0.0f, 0.0f, 0.85f), nullptr);
    }
    bCRect Rect(x, y, x + w, y + h);
    a_pDC->DrawTextA(a_uFont, a_str.c_str(), -1, &Rect, 0, a_Color, nullptr);
}

// input of the current frame
int g_iMouseX = 0, g_iMouseY = 0;
int g_iHoverCluster = -1, g_iHoverLine = -1, g_iHoverLegend = -1;
GEBool g_bHoverBtn = GEFalse;
GEBool g_bHoverFocus = GEFalse;
// target groups in the legend (1.12.1): rectangles of the last frame, the hovered one, its checkbox
struct SLegTgt
{
    int iTgt, l, t, r, b, iBoxR; // x < iBoxR: the checkbox (hide / show), else "only this group"
};
std::vector<SLegTgt> g_arrLegTgt;
int g_iHoverTgt = -1;
GEBool g_bHoverTgtBox = GEFalse;
GEBool g_bHoverKindBox = GEFalse; // 1.13.36: the mouse is over a layer row's checkbox part
GEBool g_bHoverMe = GEFalse;
GEBool g_bHoverSearch = GEFalse;
bool g_bMeKeyWasDown = true, g_bMiddleWasDown = true; // edges of Space and the middle button

// Markers on the screen, grouped: NPCs whose icons would overlap at the current zoom form one group
// (GroupByPlace); zooming in splits the group. Rebuilt every frame from the visible markers.
struct SCluster
{
    int x, y;              // screen position (of its most important marker)
    int iKind;             // best visible kind
    int iImage;            // icon of its most important entry (1.12.0: targets by what to do)
    int iQuests;           // visible entries in it
    std::vector<int> arrMarkers;
};
std::vector<SCluster> g_arrClusters;

int IconSize()
{
    return std::max(18, g_L.iLineH + 4);
}

// best visible kind of a marker, -1 if none of its entries is shown
int MarkerKind(SNpcMarker const &a_Marker, int *a_pVisible, int *a_pBestEntry = nullptr)
{
    int iBest = -1, iVisible = 0, iBestEntry = -1;
    for (int i : a_Marker.arrEntries)
        if (Shown(g_arrEntries[i]))
        {
            ++iVisible;
            if (iBest < 0 || g_arrEntries[i].iKind < iBest)
                iBest = g_arrEntries[i].iKind, iBestEntry = i;
        }
    if (a_pVisible)
        *a_pVisible = iVisible;
    if (a_pBestEntry)
        *a_pBestEntry = iBestEntry;
    return iBest;
}

void BuildClusters()
{
    g_arrClusters.clear();
    struct SItem
    {
        int iMarker, iKind, iVisible, x, y, iImage;
    };
    std::vector<SItem> arrItems;
    for (int i = 0; i < static_cast<int>(g_arrMarkers.size()); ++i)
    {
        SItem it;
        it.iMarker = i;
        int iBestEntry = -1;
        it.iKind = MarkerKind(g_arrMarkers[i], &it.iVisible, &iBestEntry);
        if (it.iKind < 0)
            continue;
        it.iImage = EntryImage(g_arrEntries[iBestEntry]);
        GEFloat u, v;
        WorldToMap(g_arrMarkers[i].fX, g_arrMarkers[i].fZ, u, v);
        MapToScreen(u, v, it.x, it.y);
        arrItems.push_back(it);
    }
    // most important first, so a group sits where its green marker is
    std::stable_sort(arrItems.begin(), arrItems.end(), [](SItem const &a, SItem const &b) { return a.iKind < b.iKind; });
    int iR = IconSize();
    int iR2 = qml::JoinRadius2(g_Settings.bGroup != GEFalse, iR); // 1.13.30: one spot = one marker with a number
    for (SItem const &it : arrItems)
    {
        SCluster *pJoin = nullptr;
        if (iR2 > 0)
            for (SCluster &c : g_arrClusters)
            {
                int dx = c.x - it.x, dy = c.y - it.y;
                if (dx * dx + dy * dy <= iR2)
                {
                    pJoin = &c;
                    break;
                }
            }
        if (!pJoin)
        {
            SCluster c;
            c.x = it.x;
            c.y = it.y;
            c.iKind = it.iKind;
            c.iImage = it.iImage; // items come most important first: the first one gives the icon
            c.iQuests = 0;
            g_arrClusters.push_back(c);
            pJoin = &g_arrClusters.back();
        }
        pJoin->arrMarkers.push_back(it.iMarker);
        pJoin->iQuests += it.iVisible;
        pJoin->iKind = std::min(pJoin->iKind, it.iKind);
    }
}

void UpdateMapHover()
{
    g_iHoverCluster = -1;
    if (g_iMouseX < g_L.iPanelW)
        return;
    int iR = IconSize() / 2 + 4;
    int iBestD = iR * iR;
    for (int i = 0; i < static_cast<int>(g_arrClusters.size()); ++i)
    {
        SCluster const &c = g_arrClusters[i];
        int d = (c.x - g_iMouseX) * (c.x - g_iMouseX) + (c.y - g_iMouseY) * (c.y - g_iMouseY);
        if (d <= iBestD)
            iBestD = d, g_iHoverCluster = i;
    }
}
int g_iFlashEntry = -1; // entry clicked in the list: its marker gets a ring
DWORD g_dwFlashUntil = 0;
DWORD g_dwPlayerFlashUntil = 0; // "to me": ring around the player

void SetFocus(std::vector<std::string> const &a_arrKeys);

// 1.13.44: the shown quests of a group of markers, and whether all of them are in focus
std::vector<std::string> ClusterQuests(SCluster const &a_c, bool *a_pAllIn)
{
    std::vector<std::string> arrKeys;
    *a_pAllIn = !g_setFocus.empty();
    for (int iMarker : a_c.arrMarkers)
        for (int i : g_arrMarkers[iMarker].arrEntries)
            if (Shown(g_arrEntries[i]))
            {
                if (!g_setFocus.count(g_arrEntries[i].strQuestKey))
                    *a_pAllIn = false;
                if (std::find(arrKeys.begin(), arrKeys.end(), g_arrEntries[i].strQuestKey) == arrKeys.end())
                    arrKeys.push_back(g_arrEntries[i].strQuestKey);
            }
    return arrKeys;
}
int ClusterClickAction(SCluster const &a_c)
{
    bool bAllIn = false;
    std::vector<std::string> arrKeys = ClusterQuests(a_c, &bAllIn);
    return qml::GroupClickAction(static_cast<int>(arrKeys.size()), bAllIn, g_fZoom >= 11.99f);
}

void DrawMap(CFFGFCWnd *a_pDesktop)
{
    Stage("map draw");
    CFFGFCDeviceContext *pDC = a_pDesktop->GetDC();
    if (!pDC)
        return;
    UpdateFocusLayered();
    {
        std::vector<int> arrK, arrT;
        std::vector<bool> arrH;
        arrK.reserve(g_arrEntries.size()), arrT.reserve(g_arrEntries.size()), arrH.reserve(g_arrEntries.size());
        for (SEntry const &e : g_arrEntries)
        {
            arrK.push_back(qml::EntryGrey(e.bDone, e.bLater) ? -1 : e.iKind);
            arrT.push_back(e.iType);
            arrH.push_back(IsHidden(e.strQuestKey) != GEFalse);
        }
        qml::LegendCounts(arrK, arrT, arrH, g_bShowHidden != GEFalse, g_arrShownKind, EKind_Count, g_arrShownTgt,
                          qml::ETI_Count, true);
    }
    EnsureFonts(g_L.iH);
    if (g_bLinesDirty)
        BuildLines(pDC);
    {
        bCRect Rect;
        pDC->CalcTextRect(g_uFont, L"Ag", -1, Rect, 0);
        g_L.iLineH = std::max(12, static_cast<int>(Rect.GetHeight()));
        pDC->CalcTextRect(g_uFontBig, L"Ag", -1, Rect, 0);
        g_L.iHeadH = std::max(14, static_cast<int>(Rect.GetHeight()));
    }

    // background and map
    Image(pDC, EImage_Black, 0, 0, g_L.iW, g_L.iH);
    if (g_pMap)
    {
        bCRect Rect(static_cast<int>(g_L.fLeft), static_cast<int>(g_L.fTop), static_cast<int>(g_L.fLeft + g_L.fMapW),
                    static_cast<int>(g_L.fTop + g_L.fMapH));
        pDC->DrawBitmap(g_pMap, &Rect, 0, 0.0f);
    }

    int iIcon = IconSize();
    // player: under the quest markers and a bit larger, so an NPC next to the player (a companion, 1.6.1 screenshot:
    // Sinikar) is not hidden and the player still shows around it
    if (g_bPlayerPos)
    {
        GEFloat u, v;
        WorldToMap(g_fPlayerX, g_fPlayerZ, u, v);
        int x, y;
        MapToScreen(u, v, x, y);
        int s = iIcon + iIcon / 3;
        Image(pDC, EImage_Player, x - s / 2, y - s / 2, x + s / 2, y + s / 2);
    }

    // markers / groups: take, running, blocked, ready (ready on top)
    for (int k = EKind_Count - 1; k >= 0; --k)
        for (SCluster const &c : g_arrClusters)
        {
            if (c.iKind != k)
                continue;
            bool bCount = qml::CountShown(c.iQuests); // 1.13.30: also one NPC with several quests (Kayor: 3)
            int s = bCount ? iIcon + iIcon / 4 : iIcon;
            if (c.x < g_L.iPanelW - s || c.x > g_L.iW + s || c.y < -s || c.y > g_L.iH + s)
                continue;
            Image(pDC, c.iImage, c.x - s / 2, c.y - s / 2, c.x + s / 2, c.y + s / 2);
            if (bCount)
            {
                wchar_t buf[16];
                swprintf_s(buf, L"%d", c.iQuests);
                // 1.13.33: a dark outline - white alone was lost on yellow / blue icons
                for (int d = 0; d < 4; ++d)
                    Text(pDC, g_uFontBold, buf, c.x + s / 2 - 4 + (d & 1 ? 1 : -1), c.y - 2 + (d & 2 ? 1 : -1),
                         bCFloatAlphaColor(0.0f, 0.0f, 0.0f, 1.0f));
                Text(pDC, g_uFontBold, buf, c.x + s / 2 - 4, c.y - 2, bCFloatAlphaColor(1.0f, 1.0f, 1.0f, 1.0f));
            }
        }

    // ring: hovered list line / clicked entry
    int iRingEntry = g_iHoverLine >= 0 && g_iHoverLine < static_cast<int>(g_arrLines.size())
                         ? g_arrLines[g_iHoverLine].iEntry
                         : -1;
    if (iRingEntry < 0 && ::GetTickCount() < g_dwFlashUntil)
        iRingEntry = g_iFlashEntry;
    if (iRingEntry >= 0 && iRingEntry < static_cast<int>(g_arrEntries.size()))
    {
        GEFloat u, v;
        WorldToMap(g_arrEntries[iRingEntry].fX, g_arrEntries[iRingEntry].fZ, u, v);
        int x, y;
        MapToScreen(u, v, x, y);
        int r = iIcon;
        Image(pDC, EImage_Ring, x - r, y - r, x + r, y + r);
    }

    // "to me": a ring around the player for a moment
    if (g_bPlayerPos && ::GetTickCount() < g_dwPlayerFlashUntil)
    {
        GEFloat u, v;
        WorldToMap(g_fPlayerX, g_fPlayerZ, u, v);
        int x, y;
        MapToScreen(u, v, x, y);
        int r = iIcon + iIcon / 2;
        Image(pDC, EImage_Ring, x - r, y - r, x + r, y + r);
    }

    // button "to me" at the bottom right of the map
    g_L.iMeB = -1;
    if (g_bPlayerPos)
    {
        std::wstring s = L"[к себе — Пробел]";
        int w = TextWidth(pDC, g_uFontBold, s) + 24;
        g_L.iMeR = g_L.iW - 12;
        g_L.iMeL = g_L.iMeR - w;
        g_L.iMeB = g_L.iH - 12;
        g_L.iMeT = g_L.iMeB - (g_L.iLineH + 12);
        Image(pDC, EImage_Panel, g_L.iMeL, g_L.iMeT, g_L.iMeR, g_L.iMeB);
        Image(pDC, EImage_Panel, g_L.iMeL, g_L.iMeT, g_L.iMeR, g_L.iMeB);
        if (g_bHoverMe)
            Image(pDC, EImage_Hilite, g_L.iMeL, g_L.iMeT, g_L.iMeR, g_L.iMeB);
        Text(pDC, g_uFontBold, s, g_L.iMeL + 12, g_L.iMeT + 6, bCFloatAlphaColor(1.0f, 0.9f, 0.7f, 1.0f));
    }

    // focus banner at the top of the map
    g_L.iFocusB = -1;
    if (!g_setFocus.empty() || g_iTgtOnly >= 0 || g_iKindOnly >= 0)
    {
        std::wstring s = L"Показан только квест: «" + g_strFocusTitle + L"»";
        if (g_setFocus.empty() && g_iTgtOnly < 0)
        {
            wchar_t buf[128];
            swprintf_s(buf, L"Показаны только: %s (%d)", g_arrKindName[g_iKindOnly], g_arrShownKind[g_iKindOnly]);
            s = buf;
        }
        else if (g_setFocus.empty())
        {
            wchar_t buf[96];
            swprintf_s(buf, L"Показаны только квесты типа: %s (%d)", g_arrTgtName[g_iTgtOnly], g_arrShownTgt[g_iTgtOnly]);
            s = buf;
        }
        bool bPinned = false;
        for (SEntry const &e : g_arrEntries)
            if (!g_strPinned.empty() && e.strNpcId == g_strPinned && g_setFocus.count(e.strQuestKey))
            {
                s += L"   только: " + e.strAction;
                bPinned = true;
                break;
            }
        s += bPinned ? L"   [весь квест — щелчок по строке, все — ПКМ]" : L"   [показать все — ПКМ]";
        int w = std::min(TextWidth(pDC, g_uFontBold, s) + 24, g_L.iW - g_L.iPanelW - 20);
        s = Fit(pDC, g_uFontBold, s, w - 24);
        g_L.iFocusL = g_L.iPanelW + (g_L.iW - g_L.iPanelW - w) / 2;
        g_L.iFocusR = g_L.iFocusL + w;
        g_L.iFocusT = 8;
        g_L.iFocusB = g_L.iFocusT + g_L.iLineH + 12;
        Image(pDC, EImage_Panel, g_L.iFocusL, g_L.iFocusT, g_L.iFocusR, g_L.iFocusB);
        Image(pDC, EImage_Panel, g_L.iFocusL, g_L.iFocusT, g_L.iFocusR, g_L.iFocusB);
        if (g_bHoverFocus)
            Image(pDC, EImage_Hilite, g_L.iFocusL, g_L.iFocusT, g_L.iFocusR, g_L.iFocusB);
        Text(pDC, g_uFontBold, s, g_L.iFocusL + 12, g_L.iFocusT + 6, bCFloatAlphaColor(1.0f, 0.9f, 0.7f, 1.0f));
    }

    // panel
    Image(pDC, EImage_Panel, 0, 0, g_L.iPanelW, g_L.iH);
    int x0 = 12, y = 10;
    Text(pDC, g_uFontBig, L"Квесты на карте", x0, y, bCFloatAlphaColor(1.0f, 0.9f, 0.7f, 1.0f));
    {
        std::wstring strBtn = g_Settings.bListCollapsed && g_setToggledPlaces.empty() ? L"[развернуть всё]"
                              : !g_Settings.bListCollapsed && g_setToggledPlaces.empty() ? L"[свернуть всё]"
                              : g_Settings.bListCollapsed ? L"[свернуть всё]" : L"[развернуть всё]";
        int w = TextWidth(pDC, g_uFont, strBtn);
        g_L.iBtnR = g_L.iPanelW - 10;
        g_L.iBtnL = g_L.iBtnR - w;
        g_L.iBtnT = y + (g_L.iHeadH - g_L.iLineH) / 2;
        g_L.iBtnB = g_L.iBtnT + g_L.iLineH + 2;
        if (g_bHoverBtn)
            Image(pDC, EImage_Hilite, g_L.iBtnL - 4, g_L.iBtnT - 1, g_L.iBtnR + 4, g_L.iBtnB);
        Text(pDC, g_uFont, strBtn, g_L.iBtnL, g_L.iBtnT, bCFloatAlphaColor(0.85f, 0.85f, 0.85f, 1.0f));
    }
    y += g_L.iHeadH + 6;

    // search line
    {
        g_L.iSearchT = y - 2;
        g_L.iSearchB = y + g_L.iLineH + 4;
        Image(pDC, EImage_Panel, 6, g_L.iSearchT, g_L.iPanelW - 6, g_L.iSearchB);
        if (g_bTyping || g_bHoverSearch)
            Image(pDC, EImage_Hilite, 6, g_L.iSearchT, g_L.iPanelW - 6, g_L.iSearchB);
        std::wstring s;
        bCFloatAlphaColor Color(0.95f, 0.95f, 0.95f, 1.0f);
        if (g_strQuery.empty() && !g_bTyping)
        {
            s = L"Поиск: квест, NPC, место (щёлкни)";
            Color = bCFloatAlphaColor(0.65f, 0.65f, 0.65f, 1.0f);
        }
        else
        {
            s = L"Поиск: " + g_strQuery;
            if (g_bTyping && (::GetTickCount() / 500) % 2 == 0)
                s += L"|";
            if (!g_bTyping)
                s += L"   [ПКМ — сброс]";
        }
        Text(pDC, g_uFont, Fit(pDC, g_uFont, s, g_L.iPanelW - 30), x0, y, Color);
        y = g_L.iSearchB + 6;
    }

    // legend at the bottom
    // target icons under the "targets" line (1.12.0): only kinds that exist now, "убить 48"
    int iLegIcon = g_L.iLineH - 2;
    std::vector<int> arrTgt, arrTgtW, arrTgtX, arrTgtRow;
    std::vector<std::wstring> arrTgtText;
    // 1.12.1: [☑][icon] name count - the box hides / shows the group, the rest shows only this group
    int iBoxW = TextWidth(pDC, g_uFont, L"☑") + 2;
    for (int j = 1; j <= qml::ETI_Count; ++j)
    {
        int t = j % qml::ETI_Count; // "other" last
        if (g_arrShownTgt[t] <= 0 && g_iTgtOnly != t)
            continue;
        wchar_t buf[64];
        swprintf_s(buf, L"%s %d", g_arrTgtName[t], g_arrShownTgt[t]);
        arrTgt.push_back(t);
        arrTgtText.push_back(buf);
        arrTgtW.push_back(iBoxW + iLegIcon + 4 + TextWidth(pDC, g_uFont, buf));
    }
    int iIconRows = qml::FlowRows(arrTgtW, g_L.iPanelW - (x0 + 8 + iLegIcon) - 10, 16, arrTgtX, arrTgtRow);
    g_L.iLegendIconRows = iIconRows;
    int iLegendLines = EKind_Count + 4 + iIconRows; // kinds, target icons, "group", "world", "hidden", help
    g_L.iLegendTop = g_L.iH - 10 - iLegendLines * (g_L.iLineH + 4);
    g_L.iListTop = y;
    g_L.iListBottom = g_L.iLegendTop - 8;

    int iStep = g_L.iLineH + 4;
    int iVisible = std::max(1, (g_L.iListBottom - g_L.iListTop) / iStep);
    int iMaxScroll = std::max(0, static_cast<int>(g_arrLines.size()) - iVisible);
    g_iScroll = std::max(0, std::min(g_iScroll, iMaxScroll));
    if (g_arrLines.empty())
        Text(pDC, g_uFont,
             g_bShowHidden          ? L"Скрытых квестов нет."
             : g_strQuery.empty() ? L"Нечего показать: включите слои внизу."
                                  : L"Ничего не найдено (слои внизу тоже учитываются).",
             x0, y, bCFloatAlphaColor(0.8f, 0.8f, 0.8f, 1.0f));
    for (int i = g_iScroll; i < static_cast<int>(g_arrLines.size()) && i < g_iScroll + iVisible; ++i)
    {
        SLine const &l = g_arrLines[i];
        int ly = g_L.iListTop + (i - g_iScroll) * iStep;
        if (i == g_iHoverLine)
            Image(pDC, EImage_Hilite, 4, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
        if (l.bHeader)
            Text(pDC, g_uFontBold, l.strText, x0, ly, bCFloatAlphaColor(1.0f, 0.9f, 0.7f, 1.0f));
        else
        {
            int k = g_arrEntries[l.iEntry].iKind;
            int s = g_L.iLineH - 2;
            Image(pDC, EntryImage(g_arrEntries[l.iEntry]), x0 + 4, ly + 2, x0 + 4 + s, ly + 2 + s);
            Text(pDC, g_uFont, l.strText, x0 + 8 + s, ly,
                 g_bShowHidden || qml::EntryGrey(g_arrEntries[l.iEntry].bDone, g_arrEntries[l.iEntry].bLater)
                     ? bCFloatAlphaColor(0.7f, 0.7f, 0.7f, 1.0f)
                                                               : g_arrKindColor[k]);
            if (i == g_iHoverLine)
            {
                // 1.13.0: hide the quest (normal view) / show it again ("show hidden" view)
                int bw = g_L.iLineH + 6, bx = g_L.iPanelW - 10 - bw;
                Image(pDC, EImage_Panel, bx, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
                if (g_bHoverLineBtn)
                    Image(pDC, EImage_Hilite, bx, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
                Text(pDC, g_uFontBold, g_bShowHidden ? L"↺" : L"✕", bx + 6, ly,
                     g_bShowHidden ? bCFloatAlphaColor(0.5f, 1.0f, 0.5f, 1.0f) : bCFloatAlphaColor(1.0f, 0.5f, 0.45f, 1.0f));
            }
        }
    }
    if (g_iScroll > 0)
        Text(pDC, g_uFont, L"▲", g_L.iPanelW - 24, g_L.iListTop, bCFloatAlphaColor(1, 1, 1, 0.8f));
    if (g_iScroll < iMaxScroll)
        Text(pDC, g_uFont, L"▼", g_L.iPanelW - 24, g_L.iListBottom - iStep, bCFloatAlphaColor(1, 1, 1, 0.8f));

    // legend
    for (int k = 0; k < EKind_Count; ++k)
    {
        int ly = g_L.iLegendTop + qml::LegendRowOf(k, iIconRows) * iStep;
        int s = g_L.iLineH - 2;
        // 1.13.36: [icon ☑] = the layer on/off, the name = only this layer (like the type rows)
        g_iKindBoxR = x0 + 8 + s + iBoxW;
        GEBool bOnly = g_iKindOnly == k;
        if (bOnly)
            Image(pDC, EImage_Hilite, 4, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
        if (k == g_iHoverLegend)
            Image(pDC, EImage_Hilite, g_bHoverKindBox ? 4 : g_iKindBoxR, ly - 1,
                  g_bHoverKindBox ? g_iKindBoxR : g_L.iPanelW - 4, ly + iStep - 1);
        GEBool bBox = g_Settings.arrShow[k];
        GEBool bOn = g_iKindOnly >= 0 ? bOnly : bBox;
        if (bOn)
            Image(pDC, EImage_Ready + k, x0 + 4, ly + 2, x0 + 4 + s, ly + 2 + s);
        wchar_t buf[96];
        swprintf_s(buf, L"%s %s (%d)", bBox ? L"☑" : L"☐", g_arrKindName[k], g_arrShownKind[k]);
        Text(pDC, bOnly ? g_uFontBold : g_uFont, buf, x0 + 8 + s, ly,
             bOn ? g_arrKindColor[k] : bCFloatAlphaColor(0.6f, 0.6f, 0.6f, 1.0f));
    }
    g_arrLegTgt.clear();
    for (size_t i = 0; i < arrTgt.size(); ++i)
    {
        int t = arrTgt[i];
        int ly = g_L.iLegendTop + (EKind_Target + 1 + arrTgtRow[i]) * iStep;
        int lx = x0 + 8 + iLegIcon + arrTgtX[i];
        SLegTgt r = {t, lx - 3, ly - 1, lx + arrTgtW[i] + 3, ly + iStep - 1, lx + iBoxW};
        g_arrLegTgt.push_back(r);
        GEBool bHidden = (g_Settings.uHideTargets & (1u << t)) != 0;
        GEBool bOnly = g_iTgtOnly == t;
        // shown: the only group; else layer on and the group not hidden
        GEBool bOn = g_iTgtOnly >= 0 ? bOnly : !bHidden; // 1.13.31: types of all quests, not of the targets layer
        if (bOnly)
            Image(pDC, EImage_Hilite, r.l, r.t, r.r, r.b);
        if (static_cast<int>(i) == g_iHoverTgt)
            Image(pDC, EImage_Hilite, g_bHoverTgtBox ? r.l : r.iBoxR, r.t, g_bHoverTgtBox ? r.iBoxR : r.r, r.b);
        bCFloatAlphaColor Col = bOn ? g_arrKindColor[EKind_Target] : bCFloatAlphaColor(0.6f, 0.6f, 0.6f, 1.0f);
        Text(pDC, g_uFont, bHidden ? L"☐" : L"☑", lx, ly, Col);
        if (!bHidden || bOnly)
            Image(pDC, TargetImage(t), lx + iBoxW, ly + 2, lx + iBoxW + iLegIcon, ly + 2 + iLegIcon);
        Text(pDC, bOnly ? g_uFontBold : g_uFont, arrTgtText[i], lx + iBoxW + iLegIcon + 4, ly, Col);
    }
    {
        int ly = g_L.iLegendTop + qml::LegendRowOf(EKind_Count, iIconRows) * iStep;
        if (g_iHoverLegend == EKind_Count)
            Image(pDC, EImage_Hilite, 4, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
        int s = g_L.iLineH - 2;
        Text(pDC, g_uFont, g_Settings.bGroup ? L"☑ Группировать по месту" : L"☐ Группировать по месту", x0 + 8 + s, ly,
             g_Settings.bGroup ? bCFloatAlphaColor(0.9f, 0.9f, 0.9f, 1.0f) : bCFloatAlphaColor(0.6f, 0.6f, 0.6f, 1.0f));
        ly += iStep;
        if (g_iHoverLegend == EKind_Count + 1)
            Image(pDC, EImage_Hilite, 4, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
        wchar_t strWorld[96];
        swprintf_s(strWorld, L"%s Метки в мире (до %d м, квест из фокуса — всегда)",
                   g_Settings.bWorldMarkers ? L"☑" : L"☐", g_Settings.iWorldRadius);
        Text(pDC, g_uFont, Fit(pDC, g_uFont, strWorld, g_L.iPanelW - 30 - s), x0 + 8 + s, ly,
             g_Settings.bWorldMarkers ? bCFloatAlphaColor(0.9f, 0.9f, 0.9f, 1.0f) : bCFloatAlphaColor(0.6f, 0.6f, 0.6f, 1.0f));
        ly += iStep;
        if (g_iHoverLegend == EKind_Count + 2)
            Image(pDC, EImage_Hilite, 4, ly - 1, g_L.iPanelW - 4, ly + iStep - 1);
        wchar_t strHidden[128];
        swprintf_s(strHidden, L"%s Скрытые квесты (%d) — %s", g_bShowHidden ? L"☑" : L"☐",
                   static_cast<int>(g_mapHidden.size()),
                   g_bShowHidden ? L"↺ в строке вернёт квест" : L"✕ в строке списка скроет квест");
        Text(pDC, g_uFont, Fit(pDC, g_uFont, strHidden, g_L.iPanelW - 30 - s), x0 + 8 + s, ly,
             g_bShowHidden ? bCFloatAlphaColor(0.9f, 0.9f, 0.9f, 1.0f) : bCFloatAlphaColor(0.6f, 0.6f, 0.6f, 1.0f));
        std::wstring strHelp = L"Колесо — масштаб, мышь — двигать, " + Widen(g_Settings.strHotkey) + L"/Esc — закрыть";
        Text(pDC, g_uFont, Fit(pDC, g_uFont, strHelp, g_L.iPanelW - 20), x0, ly + iStep,
             bCFloatAlphaColor(0.7f, 0.7f, 0.7f, 1.0f));
    }

    // tooltip of the hovered marker / group: NPC (bold) and its quests
    if (g_iHoverCluster >= 0 && g_iHoverCluster < static_cast<int>(g_arrClusters.size()))
    {
        SCluster const &c = g_arrClusters[g_iHoverCluster];
        int const MAX_TIP_LINES = 22;
        std::vector<std::pair<std::wstring, int>> arrTip;
        int iHidden = 0;
        if (c.arrMarkers.size() > 1)
        {
            arrTip.push_back({qml::GroupTip(static_cast<int>(c.arrMarkers.size()), c.iQuests, ClusterClickAction(c)), -2});
        }
        for (int iMarker : c.arrMarkers)
        {
            SNpcMarker const &m = g_arrMarkers[iMarker];
            for (size_t j = 0; j < m.arrEntries.size(); ++j)
            {
                SEntry const &e = g_arrEntries[m.arrEntries[j]];
                if (!Shown(e))
                    continue;
                if (static_cast<int>(arrTip.size()) >= MAX_TIP_LINES)
                {
                    ++iHidden;
                    continue;
                }
                // NPC header before its first visible quest
                GEBool bHeader = GETrue;
                for (size_t q = 0; q < j; ++q)
                    if (Shown(g_arrEntries[m.arrEntries[q]]))
                        bHeader = GEFalse;
                if (bHeader)
                    arrTip.push_back({e.strNpc, -1});
                arrTip.push_back({L"   " + e.strQuest + L" — " + e.strAction + (e.uXP ? L"  +" + XPText(e.uXP) + L" опыта" : L""),
                                  qml::EntryGrey(e.bDone, e.bLater) ? -2 : e.iKind});
            }
        }
        if (iHidden)
        {
            wchar_t buf[64];
            swprintf_s(buf, L"… и ещё %d", iHidden);
            arrTip.push_back({buf, -2});
        }
        if (c.arrMarkers.size() == 1)
        {
            // 1.13.31: in the focused quest a click keeps only this target (like a list line)
            bool bAllIn = !g_setFocus.empty();
            for (int ie : g_arrMarkers[c.arrMarkers[0]].arrEntries)
                if (Shown(g_arrEntries[ie]) && !g_setFocus.count(g_arrEntries[ie].strQuestKey))
                    bAllIn = false;
            int iAct = qml::MapClickAction(bAllIn, g_strPinned == g_arrMarkers[c.arrMarkers[0]].strNpcId);
            arrTip.push_back({iAct == 1   ? L"щелчок — только эта цель"
                              : iAct == 2 ? L"щелчок — весь квест"
                              : g_setFocus.empty() ? L"щелчок — показать только эти квесты"
                                                   : L"щелчок — показать квесты этого NPC",
                              -2});
        }
        int w = 0;
        for (auto const &tl : arrTip)
            w = std::max(w, TextWidth(pDC, tl.second == -1 ? g_uFontBold : g_uFont, tl.first));
        w += 20;
        int h = static_cast<int>(arrTip.size()) * iStep + 10;
        int tx = g_iMouseX + 18, ty = g_iMouseY + 12;
        if (tx + w > g_L.iW)
            tx = g_iMouseX - 18 - w;
        if (ty + h > g_L.iH)
            ty = g_L.iH - h;
        if (ty < 0)
            ty = 0;
        if (tx < 0)
            tx = 0;
        Image(pDC, EImage_Panel, tx, ty, tx + w, ty + h);
        Image(pDC, EImage_Panel, tx, ty, tx + w, ty + h);
        int yy = ty + 5;
        for (auto const &tl : arrTip)
        {
            bCFloatAlphaColor Color = tl.second >= 0    ? g_arrKindColor[tl.second]
                                      : tl.second == -1 ? bCFloatAlphaColor(1.0f, 0.9f, 0.7f, 1.0f)
                                                        : bCFloatAlphaColor(0.75f, 0.75f, 0.75f, 1.0f);
            Text(pDC, tl.second == -1 ? g_uFontBold : g_uFont, tl.first, tx + 10, yy, Color);
            yy += iStep;
        }
    }
}

// --- input ---------------------------------------------------------------------------------------------------------

GEBool g_bHotkeyWasDown = GEFalse, g_bEscWasDown = GEFalse, g_bButtonWasDown = GEFalse;
GEBool g_bDragging = GEFalse;
int g_iPressX = 0, g_iPressY = 0;
qml::SClick g_Click; // 1.13.57
GEFloat g_fPressU = 0, g_fPressV = 0;

GEBool KeyDown(int a_iCode)
{
    eCKeyboard *pKeyboard = a_iCode > 0 ? AppKeyboard() : nullptr;
    return pKeyboard && pKeyboard->KeyPressed(static_cast<eCInpShared::eEKeyboardStateOffset>(a_iCode));
}

GEBool CanOpen()
{
    gCSession &Session = gCSession::GetInstance();
    if (Session.IsPaused())
        return GEFalse;
    gCGUIManager *pGui = Session.GetGUIManager();
    if (!pGui || pGui->IsMenuOpen() || pGui->IsAnyPageOpen())
        return GEFalse;
    gCInfoManager_PS *pInfo = gCInfoManager_PS::GetInstance();
    if (!pInfo || static_cast<GEBool>(pInfo->IsRunning))
        return GEFalse;
    if (!Session.GetPlayer() || !gCQuestManager_PS::GetInstance())
        return GEFalse;
    return GETrue;
}

void ClearFocus();

// "only this quest" survives closing the map (1.6.4 bug report): on reopen the title is rebuilt from the new
// entries; a quest that has no markers any more (solved) ends the focus
void RefreshFocus()
{
    if (g_setFocus.empty())
        return;
    std::wstring strTitle;
    std::set<std::string> setLeft;
    for (SEntry const &e : g_arrEntries)
        if (g_setFocus.count(e.strQuestKey))
        {
            if (strTitle.empty())
                strTitle = e.strQuest;
            setLeft.insert(e.strQuestKey);
        }
    if (setLeft.empty())
    {
        ClearFocus();
        return;
    }
    g_setFocus = setLeft;
    if (g_setFocus.size() > 1)
    {
        wchar_t buf[32];
        swprintf_s(buf, L" и ещё %d", static_cast<int>(g_setFocus.size()) - 1);
        strTitle += buf;
    }
    g_strFocusTitle = strTitle;
    // the followed marker is gone (item picked up, NPC dead ...): the whole quest again
    if (!g_strPinned.empty() && std::none_of(g_arrEntries.begin(), g_arrEntries.end(), [](SEntry const &e) {
            return e.strNpcId == g_strPinned && g_setFocus.count(e.strQuestKey);
        }))
        g_strPinned.clear();
}

void Open()
{
    LoadImages();
    Collect();
    g_bLinesDirty = GETrue;
    g_iScroll = 0;
    g_iHoverCluster = g_iHoverLine = g_iHoverLegend = g_iHoverTgt = -1;
    g_bDragging = GEFalse;
    g_bButtonWasDown = GETrue; // a button held while opening is not a click
    qml::MapOpened(g_Click);
    g_arrLines.clear(); // 1.13.57: their entry numbers belong to the old collection
    g_bRightWasDown = GETrue;
    g_bMeKeyWasDown = g_bMiddleWasDown = true;
    g_dwPlayerFlashUntil = 0;
    g_iFlashEntry = -1;        // entries were collected anew
    RefreshFocus();
    g_dwFlashUntil = 0;
    gCSession::GetInstance().Pause();
    eCGUIModule::GetInstance().ShowCursor(GETrue);
    eCActionMapper::GetInstance().EnableDelegates(GEFalse);
    g_bOpen = GETrue;
    Log("window: open (zoom %.2f, centre %.3f %.3f, last frame %d child windows, query '%s')", g_fZoom, g_fCenterU,
        g_fCenterV, g_iPrevChildren, Narrow(g_strQuery).c_str());
}

// The pause of gCSession is one bit (Game.dll: Pause sets, Resume clears [this+0xD0] bit 0), not a counter.
// If Esc also opens the game menu (or a page opens), an immediate Resume() would unpause the game under that
// menu, and hiding the cursor would hide the menu's cursor. So the game state is restored two frames later and
// only when no menu/page is open; it is resumed only if it is still paused then.
GEBool g_bRestorePending = GEFalse;
int g_iRestoreDelay = 0;

void ShowHudWindows();
void HideHudWindows();

void RestoreGame()
{
    g_bRestorePending = GEFalse;
    eCGUIModule::GetInstance().ShowCursor(GEFalse);
    eCActionMapper::GetInstance().EnableDelegates(GETrue);
    if (gCSession::GetInstance().IsPaused())
        gCSession::GetInstance().Resume();
    Log("window: game resumed");
}

void Close(GEBool a_bImmediate)
{
    if (!g_bOpen)
        return;
    g_bOpen = GEFalse;
    g_bDragging = GEFalse;
    g_bTyping = GEFalse; // the query stays, like the focus
    g_bShowHidden = GEFalse; // the world never shows hidden quests
    ShowHudWindows();
    if (a_bImmediate)
        RestoreGame();
    else
    {
        g_bRestorePending = GETrue;
        g_iRestoreDelay = 2;
    }
    Log("window: closed%s", a_bImmediate ? " (immediate restore)" : "");
}

// Called every frame while the window is closed.
void ProcessPendingRestore()
{
    if (!g_bRestorePending)
        return;
    if (g_iRestoreDelay > 0)
    {
        --g_iRestoreDelay;
        return;
    }
    gCGUIManager *pGui = gCSession::GetInstance().GetGUIManager();
    if (pGui && (pGui->IsMenuOpen() || pGui->IsAnyPageOpen()))
        return; // the menu/page owns pause and cursor now; restore after it is closed
    RestoreGame();
}

GEFloat g_fUnfocusZoom = 1.0f, g_fUnfocusU = 0.5f, g_fUnfocusV = 0.5f; // view before "only this quest"

// back to all quests and to the view before the first focus
void ClearFocus()
{
    if (g_setFocus.empty())
        return;
    g_fZoom = g_fUnfocusZoom;
    g_fCenterU = g_fUnfocusU;
    g_fCenterV = g_fUnfocusV;
    ClampView();
    g_setFocus.clear();
    g_strFocusTitle.clear();
    g_strPinned.clear();
    g_bLinesDirty = GETrue;
    g_iScroll = 0;
}

// show only the given quests; the view is fitted to all their markers
void SetFocus(std::vector<std::string> const &a_arrKeys)
{
    g_strPinned.clear();
    if (g_setFocus.empty())
    {
        g_fUnfocusZoom = g_fZoom;
        g_fUnfocusU = g_fCenterU;
        g_fUnfocusV = g_fCenterV;
    }
    g_setFocus.clear();
    for (std::string const &k : a_arrKeys)
        g_setFocus.insert(k);
    g_strFocusTitle.clear();
    GEFloat u0 = 2, v0 = 2, u1 = -1, v1 = -1;
    for (SEntry const &e : g_arrEntries)
    {
        if (!g_setFocus.count(e.strQuestKey))
            continue;
        if (g_strFocusTitle.empty())
            g_strFocusTitle = e.strQuest;
        GEFloat u, v;
        WorldToMap(e.fX, e.fZ, u, v);
        u0 = std::min(u0, u), v0 = std::min(v0, v), u1 = std::max(u1, u), v1 = std::max(v1, v);
    }
    if (g_setFocus.size() > 1)
    {
        wchar_t buf[32];
        swprintf_s(buf, L" и ещё %d", static_cast<int>(g_setFocus.size()) - 1);
        g_strFocusTitle += buf;
    }
    if (u1 >= u0)
    {
        g_fCenterU = (u0 + u1) / 2;
        g_fCenterV = (v0 + v1) / 2;
        GEFloat fAreaW = static_cast<GEFloat>(g_L.iW - g_L.iPanelW), fAreaH = static_cast<GEFloat>(g_L.iH);
        GEFloat zU = (u1 - u0) > 1e-4f ? 0.7f * fAreaW / ((u1 - u0) * g_L.fBaseW) : 12.0f;
        GEFloat zV = (v1 - v0) > 1e-4f ? 0.7f * fAreaH / ((v1 - v0) * g_L.fBaseH) : 12.0f;
        g_fZoom = std::min(std::min(zU, zV), 6.0f);
        ClampView();
    }
    g_bLinesDirty = GETrue;
    g_iScroll = 0;
}

void CenterOnEntry(int a_iEntry)
{
    SEntry const &e = g_arrEntries[a_iEntry];
    WorldToMap(e.fX, e.fZ, g_fCenterU, g_fCenterV);
    g_fZoom = std::max(g_fZoom, 3.0f);
    g_iFlashEntry = a_iEntry;
    g_dwFlashUntil = ::GetTickCount() + 2500;
}

// "to me": the player in the middle, zoomed in (a closer view keeps its zoom)
void CenterOnPlayer()
{
    if (!g_bPlayerPos)
        return;
    GEFloat u, v;
    WorldToMap(g_fPlayerX, g_fPlayerZ, u, v);
    qml::SView View = qml::ViewOnPoint({g_fZoom, g_fCenterU, g_fCenterV}, u, v);
    g_fZoom = View.fZoom;
    g_fCenterU = View.fU;
    g_fCenterV = View.fV;
    ClampView();
    g_dwPlayerFlashUntil = ::GetTickCount() + 2500;
    static int s_iLogged = 0;
    if (s_iLogged < 3)
    {
        ++s_iLogged;
        Log("to me: player %.3f %.3f -> zoom %.2f", u, v, g_fZoom);
    }
}

void Zoom(GEFloat a_fFactor)
{
    // keep the map point under the cursor in place
    GEFloat fOldW = g_L.fMapW, fOldH = g_L.fMapH;
    if (fOldW <= 0 || fOldH <= 0)
        return;
    GEFloat u = (g_iMouseX - g_L.fLeft) / fOldW, v = (g_iMouseY - g_L.fTop) / fOldH;
    if (g_iMouseX < g_L.iPanelW)
        u = g_fCenterU, v = g_fCenterV;
    GEFloat fNewZoom = std::max(1.0f, std::min(12.0f, g_fZoom * a_fFactor));
    GEFloat fNewW = g_L.fBaseW * fNewZoom, fNewH = g_L.fBaseH * fNewZoom;
    GEFloat fAreaW = static_cast<GEFloat>(g_L.iW - g_L.iPanelW);
    GEFloat fCx = g_L.iPanelW + fAreaW / 2, fCy = g_L.iH / 2.0f;
    // new left = mouse - u * newW; centre = (fCx - left) / newW
    if (g_iMouseX >= g_L.iPanelW)
    {
        g_fCenterU = (fCx - (g_iMouseX - u * fNewW)) / fNewW;
        g_fCenterV = (fCy - (g_iMouseY - v * fNewH)) / fNewH;
    }
    g_fZoom = fNewZoom;
    ClampView();
}

int LineAt(int a_iY)
{
    if (a_iY < g_L.iListTop || a_iY >= g_L.iListBottom)
        return -1;
    int i = g_iScroll + (a_iY - g_L.iListTop) / (g_L.iLineH + 4);
    return i >= 0 && i < static_cast<int>(g_arrLines.size()) ? i : -1;
}

// --- typing into the search line (1.10.0) -------------------------------------------------------------------------
// The engine gives DirectInput scan codes; the character comes from the Windows keyboard layout of the game window
// (Russian or English, as switched with Alt+Shift), Shift for capitals. Backspace repeats while held.
bool g_arrKeyWas[256] = {};
DWORD g_dwBackHeld = 0, g_dwBackRepeat = 0;
int const g_arrTypeScans[] = {2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 16, 17, 18, 19, 20, 21, 22, 23, 24,
                              25, 26, 27, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 43, 44, 45, 46, 47, 48,
                              49, 50, 51, 52, 53, 57};

GEBool ScanDown(int a_iScan)
{
    eCKeyboard *pKeyboard = AppKeyboard();
    return pKeyboard && pKeyboard->KeyPressed(static_cast<eCInpShared::eEKeyboardStateOffset>(a_iScan));
}

void StartTyping()
{
    g_bTyping = GETrue;
    for (int i = 0; i < 256; ++i) // keys held now do not type
        g_arrKeyWas[i] = i < 0xEE && ScanDown(i);
    static int s_iLogs = 0;
    if (s_iLogs++ < 3)
        Log("search: typing on (query '%s')", Narrow(g_strQuery).c_str());
}

void StopTyping(char const *a_strWhy)
{
    if (!g_bTyping)
        return;
    g_bTyping = GEFalse;
    static int s_iLogs = 0;
    if (s_iLogs++ < 10)
        Log("search: typing off (%s), query '%s' -> %u quests", a_strWhy, Narrow(g_strQuery).c_str(),
            static_cast<unsigned>(g_setQueryQuests.size()));
    // which entries (1.11.0: "Старое знакомство" not on the map although its target was "shown")
    static int s_iEntryLogs = 0;
    if (!g_strQuery.empty() && g_setQueryQuests.size() <= 6)
        for (SEntry const &e : g_arrEntries)
            if (g_setQueryQuests.count(e.strQuestKey) && s_iEntryLogs++ < 60)
                Log("  match: %s '%s' kind %d npc '%s' (%s) region '%s' at %.0f %.0f %.0f shown-kind %d",
                    e.strQuestKey.c_str(), Narrow(e.strQuest).c_str(), e.iKind, Narrow(e.strNpc).c_str(),
                    e.strNpcId.c_str(), Narrow(e.strRegion).c_str(), e.fX, e.fY, e.fZ,
                    g_Settings.arrShow[e.iKind] ? 1 : 0);
}

void ClearQuery()
{
    if (g_strQuery.empty())
        return;
    static int s_iLogs = 0;
    if (s_iLogs++ < 10)
        Log("search: query '%s' cleared", Narrow(g_strQuery).c_str());
    g_strQuery.clear();
    UpdateQueryQuests();
}

void TypeKeys()
{
    bool bShift = ScanDown(0x2A) || ScanDown(0x36);
    HWND hWnd = ::GetForegroundWindow();
    HKL hLayout = ::GetKeyboardLayout(hWnd ? ::GetWindowThreadProcessId(hWnd, nullptr) : 0);
    BYTE arrState[256] = {};
    if (bShift)
        arrState[VK_SHIFT] = 0x80;
    bool bChanged = false;
    for (int iScan : g_arrTypeScans)
    {
        bool bDown = ScanDown(iScan) != GEFalse, bWas = g_arrKeyWas[iScan];
        g_arrKeyWas[iScan] = bDown;
        if (!bDown || bWas)
            continue;
        UINT uVk = ::MapVirtualKeyExW(iScan, MAPVK_VSC_TO_VK, hLayout);
        wchar_t buf[4] = {};
        // flag 4: do not change the keyboard state (dead keys) of the game
        int n = ::ToUnicodeEx(uVk, iScan, arrState, buf, 4, 4, hLayout);
        if (n == 1)
            bChanged |= qml::EditQuery(g_strQuery, buf[0], false);
    }
    bool bBack = ScanDown(14) != GEFalse;
    DWORD dwNow = ::GetTickCount();
    if (bBack && !g_arrKeyWas[14])
    {
        g_dwBackHeld = dwNow;
        bChanged |= qml::EditQuery(g_strQuery, 0, true);
    }
    else if (bBack && dwNow - g_dwBackHeld > 450 && dwNow - g_dwBackRepeat > 40)
    {
        g_dwBackRepeat = dwNow;
        bChanged |= qml::EditQuery(g_strQuery, 0, true);
    }
    g_arrKeyWas[14] = bBack;
    bool bEnter = ScanDown(28) || ScanDown(0x9C);
    if (bEnter && !g_arrKeyWas[28])
        StopTyping("Enter");
    g_arrKeyWas[28] = bEnter;
    if (bChanged)
        UpdateQueryQuests();
}

void HandleInput()
{
    Stage("map input");
    eCMouse *pMouse = AppMouse();
    if (!pMouse)
        return; // the game is closing: no pointer this frame
    eCMouse &Mouse = *pMouse;
    bCPoint const &Pos = Mouse.GetMousePointerPos();
    // the pointer is in screen pixels, the GUI in its own (possibly scaled, e.g. Script_FontScale) desktop units:
    // the same conversion as Script_ItemMap: gui = pointer * desktop size / engine resolution
    GEU32 const *pSetup = reinterpret_cast<GEU32 const *>(&eCApplication::GetInstance().GetSetupEngineDesc());
    GEU32 uResW = pSetup[0x24 / 4], uResH = pSetup[0x28 / 4];
    if (uResW > 0 && uResH > 0 && uResW < 20000 && uResH < 20000)
    {
        g_iMouseX = static_cast<int>(static_cast<double>(Pos.GetX()) * g_L.iW / uResW + 0.5);
        g_iMouseY = static_cast<int>(static_cast<double>(Pos.GetY()) * g_L.iH / uResH + 0.5);
    }
    else
    {
        g_iMouseX = Pos.GetX();
        g_iMouseY = Pos.GetY();
    }
    static GEU32 s_uLoggedResW = 0;
    if (uResW != s_uLoggedResW)
    {
        s_uLoggedResW = uResW;
        Log("mouse: engine resolution %u x %u, GUI desktop %d x %d", uResW, uResH, g_L.iW, g_L.iH);
    }
    GEBool bOverPanel = g_iMouseX < g_L.iPanelW;

    // wheel: a notch may arrive both as a PositionZ event (with delta) and as PositionZPositive/Negative;
    // count the delta events if there are any, the +/- events only otherwise
    int iWheelDelta = 0, iWheelButtons = 0;
    for (GEU32 i = 0, n = Mouse.GetNumOccuredEvents(); i < n; ++i)
    {
        eCInpShared::eSInputMessage const &Msg = Mouse.GetOccuredEvent(i);
        if (Msg.m_InputDevice != eCInpShared::eSInputMessage::eEInputDevice_Mouse)
            continue;
        int iOffset = static_cast<int>(Msg.m_Offset.m_MouseOffset) & 0xFF;
        if (iOffset == eCInpShared::eEMouseOffset_PositionZ)
            iWheelDelta += Msg.m_iZDelta ? (Msg.m_iZDelta > 0 ? 1 : -1) : 0;
        else if (iOffset == eCInpShared::eEMouseOffset_PositionZPositive)
            ++iWheelButtons;
        else if (iOffset == eCInpShared::eEMouseOffset_PositionZNegative)
            --iWheelButtons;
    }
    int iWheel = iWheelDelta ? iWheelDelta : iWheelButtons;
    static int s_iWheelLogged = 0;
    if ((iWheelDelta || iWheelButtons) && s_iWheelLogged < 5)
    {
        ++s_iWheelLogged;
        Log("wheel: delta events %d, +/- events %d -> %d notch(es)", iWheelDelta, iWheelButtons, iWheel);
    }
    if (iWheel)
    {
        if (bOverPanel)
        {
            // clamp here as well: the hover below indexes the list with it (1.1.0: g_arrLines[-3] when scrolling up)
            int iVisible = std::max(1, (g_L.iListBottom - g_L.iListTop) / (g_L.iLineH + 4));
            int iMaxScroll = std::max(0, static_cast<int>(g_arrLines.size()) - iVisible);
            g_iScroll = std::max(0, std::min(iMaxScroll, g_iScroll - iWheel * g_Settings.iScrollLines));
        }
        else
            Zoom(std::pow(g_Settings.fZoomStep, static_cast<GEFloat>(iWheel)));
    }

    // hover (the map part is UpdateMapHover, called by Frame with the groups of this frame)
    g_iHoverLine = g_iHoverLegend = g_iHoverTgt = -1;
    g_bHoverBtn = g_bHoverLineBtn = GEFalse;
    g_bHoverFocus = (!g_setFocus.empty() || g_iTgtOnly >= 0 || g_iKindOnly >= 0) && g_L.iFocusB > 0 && g_iMouseX >= g_L.iFocusL && g_iMouseX <= g_L.iFocusR &&
                    g_iMouseY >= g_L.iFocusT && g_iMouseY <= g_L.iFocusB;
    g_bHoverMe = !bOverPanel && qml::InRect(g_iMouseX, g_iMouseY, g_L.iMeL, g_L.iMeT, g_L.iMeR, g_L.iMeB);
    g_bHoverSearch = bOverPanel && g_iMouseY >= g_L.iSearchT && g_iMouseY < g_L.iSearchB;
    if (g_bTyping)
        TypeKeys();
    if (bOverPanel)
    {
        g_iHoverLine = LineAt(g_iMouseY);
        g_bHoverLineBtn = g_iHoverLine >= 0 && g_iHoverLine < static_cast<int>(g_arrLines.size()) &&
                          !g_arrLines[g_iHoverLine].bHeader &&
                          qml::InLineButton(g_iMouseX, g_L.iPanelW, g_L.iLineH + 6);
        g_bHoverBtn = g_iMouseX >= g_L.iBtnL - 4 && g_iMouseX <= g_L.iBtnR + 4 && g_iMouseY >= g_L.iBtnT - 1 &&
                      g_iMouseY <= g_L.iBtnB;
        int iStep = g_L.iLineH + 4;
        for (size_t i = 0; i < g_arrLegTgt.size(); ++i)
        {
            SLegTgt const &r = g_arrLegTgt[i];
            if (g_iMouseX >= r.l && g_iMouseX < r.r && g_iMouseY >= r.t && g_iMouseY < r.b)
            {
                g_iHoverTgt = static_cast<int>(i);
                g_bHoverTgtBox = g_iMouseX < r.iBoxR;
            }
        }
        if (g_iMouseY >= g_L.iLegendTop &&
            g_iMouseY < g_L.iLegendTop + (EKind_Count + 3 + g_L.iLegendIconRows) * iStep)
            g_iHoverLegend =
                qml::LegendItemAt((g_iMouseY - g_L.iLegendTop) / iStep, g_L.iLegendIconRows, EKind_Count + 3);
        g_bHoverKindBox = qml::LegendBoxHit(g_iMouseX, g_iKindBoxR);
    }

    // button: drag on the map, click in the panel
    // right button: back from "only this quest" to all quests
    GEBool bRight = Mouse.ButtonPressed(eCInpShared::eEMouseOffset_Button1);
    if (bRight && !g_bRightWasDown)
    {
        StopTyping("right button");
        if (!g_setFocus.empty())
            ClearFocus();
        else if (g_iTgtOnly >= 0)
        {
            g_iTgtOnly = -1;
            g_bLinesDirty = GETrue;
            Log("legend: only target group - off (right button)");
        }
        else if (g_iKindOnly >= 0)
        {
            g_iKindOnly = -1;
            g_bLinesDirty = GETrue;
            Log("legend: only layer - off (right button)");
        }
        else if (g_bShowHidden)
        {
            g_bShowHidden = GEFalse;
            g_bLinesDirty = GETrue;
            g_iScroll = 0;
            Log("legend: hidden quests view - off (right button)");
        }
        else
            ClearQuery();
    }
    g_bRightWasDown = bRight;

    // "to me": Space or the middle button
    GEBool bKeyMe = qml::Pressed(KeyDown(g_iPlayerKeyCode) != GEFalse, g_bMeKeyWasDown) && !g_bTyping; // Space = text
    GEBool bMiddleMe = qml::Pressed(Mouse.ButtonPressed(eCInpShared::eEMouseOffset_Button2) != GEFalse, g_bMiddleWasDown);
    if (bKeyMe || bMiddleMe)
        CenterOnPlayer();

    GEBool bDown = Mouse.ButtonPressed(eCInpShared::eEMouseOffset_Button0);
    if (qml::PressBegins(g_Click, bDown != GEFalse, g_bButtonWasDown != GEFalse))
    {
        g_iPressX = g_iMouseX;
        g_iPressY = g_iMouseY;
        g_fPressU = g_fCenterU;
        g_fPressV = g_fCenterV;
        g_bDragging = GEFalse;
    }
    bool const bClick = qml::ClickEnds(g_Click, bDown != GEFalse, g_bButtonWasDown != GEFalse, g_bDragging != GEFalse);
    if (qml::DragAllowed(g_Click, bDown != GEFalse, g_bButtonWasDown != GEFalse) && g_iPressX >= g_L.iPanelW)
    {
        int dx = g_iMouseX - g_iPressX, dy = g_iMouseY - g_iPressY;
        if (g_bDragging || dx * dx + dy * dy > 16)
        {
            g_bDragging = GETrue;
            g_fCenterU = g_fPressU - dx / g_L.fMapW;
            g_fCenterV = g_fPressV - dy / g_L.fMapH;
            ClampView();
        }
    }
    if (bClick)
    {
        if (bOverPanel && g_bHoverSearch)
        {
            if (!g_bTyping)
                StartTyping();
        }
        else
            StopTyping("click elsewhere");
    }
    if (bClick && g_iPressX < g_L.iPanelW && bOverPanel && !g_bHoverSearch)
    {
        if (g_iHoverTgt >= 0 && g_iHoverTgt < static_cast<int>(g_arrLegTgt.size()))
        {
            int t = g_arrLegTgt[g_iHoverTgt].iTgt;
            if (g_bHoverTgtBox)
            {
                g_Settings.uHideTargets ^= 1u << t;
                SaveHideTargets();
                Log("legend: target group %s %s", qml::TargetKey(t),
                    g_Settings.uHideTargets & (1u << t) ? "hidden" : "shown");
            }
            else
            {
                ClearFocus();
                g_iTgtOnly = qml::ToggleOnly(g_iTgtOnly, t);
                g_iKindOnly = -1;
                Log("legend: only target group %s", g_iTgtOnly >= 0 ? qml::TargetKey(t) : "- off");
            }
            g_bLinesDirty = GETrue;
            g_iScroll = 0;
        }
        else if (g_iHoverLegend == EKind_Count)
        {
            g_Settings.bGroup = !g_Settings.bGroup;
            SaveGroup();
        }
        else if (g_iHoverLegend == EKind_Count + 1)
        {
            g_Settings.bWorldMarkers = !g_Settings.bWorldMarkers;
            SaveWorld();
        }
        else if (g_iHoverLegend == EKind_Count + 2)
        {
            g_bShowHidden = !g_bShowHidden;
            g_iTgtOnly = -1;
            g_iKindOnly = -1;
            if (!g_setFocus.empty())
            {
                g_setFocus.clear();
                g_strFocusTitle.clear();
            }
            g_bLinesDirty = GETrue;
            g_iScroll = 0;
            Log("legend: hidden quests view %s (%u hidden)", g_bShowHidden ? "on" : "off",
                static_cast<unsigned>(g_mapHidden.size()));
        }
        else if (g_iHoverLegend >= 0 && !g_bHoverKindBox)
        {
            // 1.13.36: the name - only this layer (second click: all again)
            ClearFocus();
            g_iKindOnly = qml::ToggleOnly(g_iKindOnly, g_iHoverLegend);
            g_iTgtOnly = -1;
            g_bLinesDirty = GETrue;
            g_iScroll = 0;
            Log("legend: only layer %s", g_iKindOnly >= 0 ? g_arrShowKeys[g_iKindOnly] : "- off");
        }
        else if (g_iHoverLegend >= 0)
        {
            g_Settings.arrShow[g_iHoverLegend] = !g_Settings.arrShow[g_iHoverLegend];
            SaveLayer(g_iHoverLegend);
            Log("legend: layer %s %s", g_arrShowKeys[g_iHoverLegend], g_Settings.arrShow[g_iHoverLegend] ? "on" : "off");
            g_iTgtOnly = -1;
            g_iKindOnly = -1;
            if (!g_setFocus.empty())
            {
                g_setFocus.clear(); // the layers apply to the whole map again (view stays)
                g_strFocusTitle.clear();
            }
            g_bLinesDirty = GETrue;
        }
        else if (g_bHoverBtn)
        {
            // all collapsed (or all open) -> the other way round; mixed -> back to the default
            if (g_setToggledPlaces.empty())
            {
                g_Settings.bListCollapsed = !g_Settings.bListCollapsed;
                SaveListCollapsed();
            }
            g_setToggledPlaces.clear();
            g_iScroll = 0;
            g_bLinesDirty = GETrue;
        }
        else if (g_iHoverLine >= 0 && g_iHoverLine < static_cast<int>(g_arrLines.size()))
        {
            SLine const &l = g_arrLines[g_iHoverLine];
            if (l.bHeader)
            {
                if (!g_setToggledPlaces.erase(l.strRegionKey))
                    g_setToggledPlaces.insert(l.strRegionKey);
                g_bLinesDirty = GETrue;
            }
            else if (g_bHoverLineBtn)
            {
                SEntry const &e = g_arrEntries[l.iEntry];
                if (g_mapHidden.erase(e.strQuestKey))
                    Log("hidden quests: '%s' (%s) shown again", e.strQuestKey.c_str(), Narrow(e.strQuest).c_str());
                else
                {
                    g_mapHidden[e.strQuestKey] = Narrow(e.strQuest);
                    Log("hidden quests: '%s' (%s) hidden", e.strQuestKey.c_str(), Narrow(e.strQuest).c_str());
                }
                SaveHidden();
                if (g_setFocus.count(e.strQuestKey))
                {
                    g_setFocus.clear();
                    g_strFocusTitle.clear();
                    g_strPinned.clear();
                }
                g_bLinesDirty = GETrue;
            }
            else
            {
                SEntry const &e = g_arrEntries[l.iEntry];
                bool bOnlyThis = g_setFocus.size() == 1 && g_setFocus.count(e.strQuestKey);
                if (qml::LineClickAction(bOnlyThis, !g_strPinned.empty() && g_strPinned == e.strNpcId) == 1)
                {
                    g_strPinned.clear(); // second click: the whole quest
                    Log("focus: whole quest '%s'", Narrow(e.strQuest).c_str());
                }
                else
                {
                    std::string strNpc = e.strNpcId;
                    if (!bOnlyThis)
                        SetFocus({e.strQuestKey});
                    g_strPinned = strNpc; // 1.13.11: only this line on the map / list, and in the world
                    CenterOnEntry(l.iEntry);
                    Log("focus: line '%s' - %s", Narrow(e.strQuest).c_str(), strNpc.c_str());
                }
                g_bLinesDirty = GETrue;
                g_iScroll = 0;
            }
        }
    }
    GEBool bMapClick = bClick && g_iPressX >= g_L.iPanelW && !bOverPanel;
    // click on the "to me" button
    if (bMapClick && g_bHoverMe)
    {
        CenterOnPlayer();
        bMapClick = GEFalse;
    }
    // click on the banner: show all again
    if (bMapClick && g_bHoverFocus)
    {
        if (g_setFocus.empty() && (g_iTgtOnly >= 0 || g_iKindOnly >= 0))
            g_iTgtOnly = -1, g_iKindOnly = -1, g_bLinesDirty = GETrue;
        ClearFocus();
        bMapClick = GEFalse;
    }
    // click on one NPC: show only its quests (with their other NPCs and targets)
    if (bMapClick && g_iHoverCluster >= 0 && g_iHoverCluster < static_cast<int>(g_arrClusters.size()) &&
        g_arrClusters[g_iHoverCluster].arrMarkers.size() == 1)
    {
        SNpcMarker const &m = g_arrMarkers[g_arrClusters[g_iHoverCluster].arrMarkers[0]];
        std::vector<std::string> arrKeys;
        bool bAllIn = !g_setFocus.empty();
        int iFirst = -1;
        for (int i : m.arrEntries)
            if (Shown(g_arrEntries[i]))
            {
                if (iFirst < 0)
                    iFirst = i;
                if (!g_setFocus.count(g_arrEntries[i].strQuestKey))
                    bAllIn = false;
                if (std::find(arrKeys.begin(), arrKeys.end(), g_arrEntries[i].strQuestKey) == arrKeys.end())
                    arrKeys.push_back(g_arrEntries[i].strQuestKey);
            }
        // 1.13.31: a marker of the focused quest - only this target (first click) / the whole quest (second click)
        int iAct = arrKeys.empty() ? -1 : qml::MapClickAction(bAllIn, g_strPinned == m.strNpcId);
        if (iAct == 0)
            SetFocus(arrKeys);
        else if (iAct == 1)
        {
            g_strPinned = m.strNpcId;
            Log("focus: map marker '%s' - %s", Narrow(g_arrEntries[iFirst].strQuest).c_str(), m.strNpcId.c_str());
        }
        else if (iAct == 2)
        {
            g_strPinned.clear();
            Log("focus: whole quest (map marker click)");
        }
        if (iAct > 0)
            g_bLinesDirty = GETrue, g_iScroll = 0;
        bMapClick = GEFalse;
    }
    // click on a group on the map: zoom in on it
    if (bMapClick && g_iHoverCluster >= 0 && g_iHoverCluster < static_cast<int>(g_arrClusters.size()) &&
        g_arrClusters[g_iHoverCluster].arrMarkers.size() > 1)
    {
        SCluster const &c = g_arrClusters[g_iHoverCluster];
        if (ClusterClickAction(c) == 0) // 1.13.44: one quest here (or no more zoom) - focus it
        {
            bool bAllIn = false;
            std::vector<std::string> arrKeys = ClusterQuests(c, &bAllIn);
            SetFocus(arrKeys);
            Log("focus: group of %d markers - %d quests", static_cast<int>(c.arrMarkers.size()),
                static_cast<int>(arrKeys.size()));
        }
        else
        {
            g_fCenterU = (c.x - g_L.fLeft) / g_L.fMapW;
            g_fCenterV = (c.y - g_L.fTop) / g_L.fMapH;
            g_fZoom = std::min(12.0f, g_fZoom * 1.6f);
            ClampView();
        }
    }
    if (!bDown)
        g_bDragging = GEFalse;
    g_bButtonWasDown = bDown;
}

// --- per-frame driver ----------------------------------------------------------------------------------------------

int g_iChildren = 0;       // windows painted so far in this frame
GEBool g_bDrawnThisFrame = GEFalse;
int g_iRedraws = 0;
long long g_llLastPaintEnd = 0;
double g_dTicksPerMs = 0;

// Called when the desktop window paints (first window of a frame).
void WorldFrame();
GEBool g_bWorldOn = GEFalse; // markers are drawn in the world this frame

void Frame(CFFGFCWnd *a_pDesktop)
{
    Stage("frame");
    g_bWorldOn = GEFalse;
    if (g_bKeysPending)
        ResolveKeys();
    GEBool bHot = KeyDown(g_Settings.iHotkeyCode);
    GEBool bEsc = KeyDown(g_Settings.iEscCode);
    GEBool bHotPressed = bHot && !g_bHotkeyWasDown, bEscPressed = bEsc && !g_bEscWasDown;
    g_bHotkeyWasDown = bHot;
    g_bEscWasDown = bEsc;

    if (!g_bOpen)
    {
        ProcessPendingRestore();
        if (bHotPressed && g_Settings.bEnabled && !g_bRestorePending && CanOpen())
            Open();
        if (!g_bOpen)
        {
            WorldFrame();
            return;
        }
        bHotPressed = GEFalse;
    }
    // search: while typing J is a letter and Esc only ends the typing. Esc never clears the query (1.10.0 report:
    // "the search is gone after closing the map" - Esc cleared it, and the game opened its menu on the same Esc, which
    // closed the map). The query stays like the focus; the right button clears it.
    if (g_bTyping)
    {
        bHotPressed = GEFalse;
        if (bEscPressed)
        {
            StopTyping("Esc");
            bEscPressed = GEFalse;
        }
    }
    gCGUIManager *pGui = gCSession::GetInstance().GetGUIManager();
    if (bHotPressed || bEscPressed || !pGui || pGui->IsMenuOpen() || pGui->IsAnyPageOpen())
    {
        // why (1.10.0: the map closed right after Esc / a click that only ended the typing)
        static int s_iWhyLogs = 0;
        if (s_iWhyLogs++ < 30)
            Log("window: closing - %s", bHotPressed ? "hotkey" : bEscPressed ? "Esc" : !pGui ? "no GUI"
                                        : pGui->IsMenuOpen() ? "a game menu opened" : "a game page opened");
        g_iPaintExceptions = 0; // the window worked until a normal close
        Close(GEFalse);
        return;
    }
    // something else resumed the game under the window (e.g. the U map of Script_ItemMap opened and closed over
    // ours): pause it again
    if (!gCSession::GetInstance().IsPaused())
        gCSession::GetInstance().Pause();
    if (g_Settings.bHideHud)
        HideHudWindows();
    Layout(a_pDesktop);
    BuildClusters();
    UpdateMapHover();
    HandleInput();
    Layout(a_pDesktop); // view may have changed
    BuildClusters();
    UpdateMapHover();
}

void CloseGuarded()
{
    __try
    {
        // immediate: after an exception the hook may be switched off and a deferred restore would never run
        if (g_bOpen)
            Close(GETrue);
        else if (g_bRestorePending)
            RestoreGame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_bOpen = GEFalse;
        g_bRestorePending = GEFalse;
        Log("window: exception while closing");
    }
}

// --- markers in the world (1.9.0) ----------------------------------------------------------------------------------
// While the map is closed and nothing (menu, dialogue, inventory ...) is open, every frame the NPC markers are
// projected with the game camera (eCCameraBase::WorldToScreen, as Script_ItemMap) and drawn over the scene:
// icon over the head, below it what to do and the distance. Shown: the quests chosen on the map (focus) at any
// distance - pinned to the screen edge when off screen -, otherwise the layers that are on, within WorldRadius.
// Positions of the shown NPCs are read live every 200 ms; the quest data again every 30 s and after every page.

GEBool g_bWorldBroken = GEFalse; // switched off after exceptions (until restart)
int g_iWorldExceptions = 0;
GEBool g_bPageSeen = GEFalse;    // a page / menu was open since the last collection
DWORD g_dwLivePos = 0;

void NoteWorldException(char const *a_strWhere)
{
    ++g_iWorldExceptions;
    Log("world: exception in %s (%d)", a_strWhere, g_iWorldExceptions);
    if (g_iWorldExceptions >= 5)
    {
        g_bWorldBroken = GETrue;
        Log("world: too many exceptions - world markers off until the game is restarted");
    }
}

struct SCam
{
    GEFloat px, py, pz; // camera position
    int iL, iT, iW, iH; // screen rectangle of the camera (render pixels)
    GEFloat v[16];      // view matrix (D3D row vectors), 1.9.1
    GEFloat fFX, fFY;   // projection scales proj[0][0], proj[1][1]
};

GEBool SafeCamera(SCam *a_pCam)
{
    __try
    {
        eCApplication &App = eCApplication::GetInstance();
        if (!App.IsCameraValid())
            return GEFalse;
        eCCameraBase &Cam = App.GetCurrentCamera();
        bCVector const &P = Cam.AccessPosition();
        a_pCam->px = P.GetX();
        a_pCam->py = P.GetY();
        a_pCam->pz = P.GetZ();
        bCRect &R = Cam.AccessScreen();
        a_pCam->iL = R.GetLeft();
        a_pCam->iT = R.GetTop();
        a_pCam->iW = R.GetWidth();
        a_pCam->iH = R.GetHeight();
        GEFloat const *v = reinterpret_cast<GEFloat const *>(&Cam.AccessViewMatrix());
        for (int i = 0; i < 16; ++i)
            a_pCam->v[i] = v[i];
        GEFloat const *pr = reinterpret_cast<GEFloat const *>(&Cam.AccessProjectionMatrix());
        a_pCam->fFX = pr[0];
        a_pCam->fFY = pr[5];
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteWorldException("camera");
        return GEFalse;
    }
}

GEBool SafeProject(GEFloat a_fX, GEFloat a_fY, GEFloat a_fZ, GEFloat *a_pSX, GEFloat *a_pSY, GEFloat *a_pSZ)
{
    __try
    {
        bCVector V(a_fX, a_fY, a_fZ);
        eCApplication::GetInstance().GetCurrentCamera().WorldToScreen(V);
        *a_pSX = V.GetX();
        *a_pSY = V.GetY();
        *a_pSZ = V.GetZ();
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteWorldException("WorldToScreen");
        return GEFalse;
    }
}

GEBool SafeLivePos(bCString const *a_pName, GEFloat *a_pX, GEFloat *a_pY, GEFloat *a_pZ, GEBool *a_pEnabled,
                   GEBool *a_pDead)
{
    __try
    {
        eCEntity *pEntity = gCInfo_PS::GetEntity(*a_pName);
        if (!pEntity)
            return GEFalse;
        *a_pDead = pEntity->HasPropertySet(eEPropertySetType_NPC) && gCEntity::IsDead(pEntity);
        bCVector const &Pos = pEntity->GetWorldPosition();
        *a_pX = Pos.GetX();
        *a_pY = Pos.GetY();
        *a_pZ = Pos.GetZ();
        *a_pEnabled = pEntity->IsEnabled();
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteWorldException("GetEntity (live)");
        return GEFalse;
    }
}

// decides once per frame (map closed) whether the world markers are drawn; collects the quest data when due
GEBool g_bQuickCollect = GEFalse; // 1.13.30: inventory changed / a target died - collect soon, not in 30 s
void WorldFrame()
{
    Stage("world frame");
    if (!g_Settings.bEnabled || !g_Settings.bWorldMarkers || g_bWorldBroken || g_bRestorePending)
        return;
    gCSession &Session = gCSession::GetInstance();
    gCGUIManager *pGui = Session.GetGUIManager();
    if (!pGui)
        return;
    if (pGui->IsMenuOpen() || pGui->IsAnyPageOpen())
    {
        g_bPageSeen = GETrue;
        return;
    }
    if (Session.IsPaused())
        return;
    GEFloat x, z;
    if (!SafePlayerPos(&x, &z))
        return;
    {
        static DWORD s_dwInv = 0;
        static long long s_llInv = -1;
        DWORD dwNow = ::GetTickCount();
        if (dwNow - s_dwInv >= 1000)
        {
            s_dwInv = dwNow;
            long long ll = SafePlayerInvSig();
            if (ll != -1 && s_llInv != -1 && ll != s_llInv)
                g_bQuickCollect = GETrue;
            if (ll != -1)
                s_llInv = ll;
        }
    }
    if (qml::QuickCollect(g_bQuickCollect != GEFalse, ::GetTickCount(), g_dwLastCollect, 2000))
    {
        g_bQuickCollect = GEFalse;
        g_bPageSeen = GETrue;
    }
    if (qml::NeedCollect(::GetTickCount(), g_dwLastCollect, 30000, !g_bEverCollected, g_bPageSeen != GEFalse))
    {
        g_bPageSeen = GEFalse;
        Collect(g_bEverCollected); // 1.13.51: the first world collection after a core load logs in full
        RefreshFocus(); // a finished quest / picked-up item leaves the focus
    }
    static GEBool s_bLoggedOn = GEFalse;
    if (!s_bLoggedOn)
    {
        s_bLoggedOn = GETrue;
        Log("world: markers on (radius %d m, %u NPCs with quests)", g_Settings.iWorldRadius,
            static_cast<unsigned>(g_arrMarkers.size()));
    }
    g_bWorldOn = GETrue;
}

struct SWorldMark
{
    int iMarker;
    int iKind;
    int iEntry; // entry whose action is shown
    int iMore;  // further shown entries of this NPC
    GEFloat fDist;
};

void DrawWorld(CFFGFCWnd *a_pDesktop)
{
    Stage("world draw");
    CFFGFCDeviceContext *pDC = a_pDesktop->GetDC();
    if (!pDC)
        return;
    bCRect Client;
    a_pDesktop->GetClientRect(Client);
    int W = Client.GetWidth(), H = Client.GetHeight();
    if (W <= 0 || H <= 0)
        return;
    SCam Cam;
    if (!SafeCamera(&Cam) || Cam.iW <= 0 || Cam.iH <= 0)
        return;
    GEFloat fPX, fPZ;
    if (!SafePlayerPos(&fPX, &fPZ))
        return;
    if (!(Cam.fFX > 0.01f && Cam.fFY > 0.01f))
        return;
    EnsureFonts(H);
    int iWorldLineH;
    {
        bCRect Rect;
        pDC->CalcTextRect(g_uFontWorld, L"Ag", -1, Rect, 0);
        iWorldLineH = std::max(12, static_cast<int>(Rect.GetHeight()));
    }

    DWORD dwNow = ::GetTickCount();
    GEBool bRefresh = dwNow - g_dwLivePos >= 200;
    if (bRefresh)
        g_dwLivePos = dwNow;
    GEBool bFocus = !g_setFocus.empty();
    UpdateFocusLayered();
    GEFloat fRadius = g_Settings.iWorldRadius * 100.0f;

    LARGE_INTEGER t0, t1;
    ::QueryPerformanceCounter(&t0);
    int iLive = 0;
    std::vector<SWorldMark> arrMarks;
    for (int i = 0; i < static_cast<int>(g_arrMarkers.size()); ++i)
    {
        SNpcMarker &m = g_arrMarkers[i];
        if (bFocus && !g_strPinned.empty() && m.strNpcId != g_strPinned)
            continue;
        // a margin for NPCs that walked since the last position
        GEFloat dx = m.fX - fPX, dz = m.fZ - fPZ;
        GEFloat fDist = std::sqrt(dx * dx + dz * dz);
        if (!bFocus && fDist > fRadius + 3000.0f)
            continue;
        if (bRefresh && !m.strEntity.empty())
        {
            bCString strName(m.strEntity.c_str());
            GEFloat x, y, z;
            GEBool bEnabled = GETrue, bDead = GEFalse;
            if (SafeLivePos(&strName, &x, &y, &z, &bEnabled, &bDead))
            {
                if (bDead && !m.bDead)
                    g_bQuickCollect = GETrue; // 1.13.30: a target died - the quest may have moved on
                m.bDead = bDead;
                if (!qml::NoPosition(x, y, z)) // 1.13.30: an enclave has no place of its own
                    m.fX = x, m.fY = y, m.fZ = z;
                ++iLive;
                if (!bEnabled && !m.bDisabled)
                {
                    static int s_iDisabledLogs = 0;
                    if (s_iDisabledLogs++ < 40)
                        Log("world: %s is switched off, %.0f m away%s", m.strEntity.c_str(),
                            std::sqrt((x - fPX) * (x - fPX) + (z - fPZ) * (z - fPZ)) / 100.0f,
                            (x - fPX) * (x - fPX) + (z - fPZ) * (z - fPZ) < 15000.0f * 15000.0f ? " - no marker"
                                                                                                 : " - far, kept");
                }
                m.bDisabled = !bEnabled;
            }
            dx = m.fX - fPX, dz = m.fZ - fPZ;
            fDist = std::sqrt(dx * dx + dz * dz);
        }
        // switched off: not in the story yet (FarmerRanger in a cave, 3 m away) - or only far and not loaded
        // (1.9.2 log: 19 at once, MoraSul a whole town), so hidden only near, where the game would have it loaded
        if (m.bDisabled && fDist < 15000.0f)
            continue;
        SWorldMark w = {i, -1, -1, 0, fDist};
        for (int ie : m.arrEntries)
        {
            SEntry const &e = g_arrEntries[ie];
            if (e.bDone) // 1.13.16: the focused quest's "already talked" NPCs are marked in the world too
            {
                if (!qml::DoneShown(true, g_setFocus.count(e.strQuestKey) != 0) || !Shown(e))
                    continue;
                if (w.iKind < 0)
                    w.iKind = e.iKind, w.iEntry = ie;
                else
                    ++w.iMore;
                continue;
            }
            if (qml::KillGone(e.iTgt == qml::ETI_Kill, m.bDead != GEFalse))
                continue;
            if (!qml::WorldShown(bFocus, g_setFocus.count(e.strQuestKey) != 0, LayerShown(e) != GEFalse, fDist,
                                 fRadius, g_setFocusLayered.count(e.strQuestKey) != 0))
                continue;
            if (w.iKind < 0 || e.iKind < w.iKind || (w.iEntry >= 0 && g_arrEntries[w.iEntry].bDone))
            {
                if (w.iKind >= 0)
                    ++w.iMore;
                w.iKind = e.iKind;
                w.iEntry = ie;
            }
            else
                ++w.iMore;
        }
        if (w.iKind >= 0)
            arrMarks.push_back(w);
    }
    ::QueryPerformanceCounter(&t1);
    static int s_iRefreshLogs = 0;
    if (bRefresh && s_iRefreshLogs < 3)
    {
        ++s_iRefreshLogs;
        Log("world: %d markers shown, %d positions read in %.2f ms", static_cast<int>(arrMarks.size()), iLive,
            (t1.QuadPart - t0.QuadPart) / g_dTicksPerMs);
    }
    // far ones first: the near ones are drawn on top
    std::sort(arrMarks.begin(), arrMarks.end(),
              [](SWorldMark const &a, SWorldMark const &b) { return a.fDist > b.fDist; });

    int s = std::max(24, iWorldLineH * 3 / 2); // icons only by default (1.9.2): a bit bigger than the text line
    int iMargin = s + 4;
    struct SPlaced
    {
        int iMark;
        GEFloat ox, oy;
        GEBool bOnScreen;
    };
    std::vector<SPlaced> arrPlaced;
    static int s_iProjLogs = 0;
    GEFloat const *v = Cam.v;
    for (int iw = 0; iw < static_cast<int>(arrMarks.size()); ++iw)
    {
        SWorldMark const &w = arrMarks[iw];
        SNpcMarker const &m = g_arrMarkers[w.iMarker];
        GEFloat fWX = m.fX, fWY = m.fY + 210.0f, fWZ = m.fZ; // over the head
        // own view transform (1.9.1): WorldToScreen divides by z, the point flips over when the target passes the
        // side of the camera - the pinned marker jumped from the left edge to the right one
        GEFloat vx = fWX * v[0] + fWY * v[4] + fWZ * v[8] + v[12];
        GEFloat vy = fWX * v[1] + fWY * v[5] + fWZ * v[9] + v[13];
        GEFloat vz = fWX * v[2] + fWY * v[6] + fWZ * v[10] + v[14];
        GEFloat ox, oy;
        GEBool bOnScreen = qml::PlaceFromView(vx, vy, vz, Cam.fFX, Cam.fFY, static_cast<GEFloat>(W),
                                              static_cast<GEFloat>(H), static_cast<GEFloat>(iMargin),
                                              static_cast<GEFloat>(iMargin), static_cast<GEFloat>(W - iMargin),
                                              static_cast<GEFloat>(H - iMargin - iWorldLineH - 4), ox, oy);
        if (s_iProjLogs < 6)
        {
            ++s_iProjLogs;
            Log("world: %s at (%.0f %.0f %.0f) -> view %.0f %.0f %.0f -> gui %.0f %.0f of %d x %d, on screen %d",
                m.strEntity.c_str(), fWX, fWY, fWZ, vx, vy, vz, ox, oy, W, H, bOnScreen ? 1 : 0);
        }
        if (!bOnScreen && !bFocus)
            continue;
        arrPlaced.push_back({iw, ox, oy, bOnScreen});
    }
    // "looked at": the on-screen marker nearest the screen centre, within 12 % of the screen height
    GEFloat fCx = W / 2.0f, fCy = H / 2.0f, fLookR = H * 0.12f;
    int iLook = -1;
    GEFloat fBest = 1e30f;
    for (int i = 0; i < static_cast<int>(arrPlaced.size()); ++i)
    {
        SPlaced const &pl = arrPlaced[i];
        // the icon is drawn above its point: its middle counts
        GEFloat dx = pl.ox - fCx, dy = pl.oy - s / 2.0f - fCy, d = dx * dx + dy * dy;
        if (pl.bOnScreen && d <= fLookR * fLookR && d < fBest)
            fBest = d, iLook = i;
    }
    for (int i = 0; i < static_cast<int>(arrPlaced.size()); ++i)
    {
        SPlaced const &pl = arrPlaced[i];
        SWorldMark const &w = arrMarks[pl.iMark];
        GEFloat ox = pl.ox, oy = pl.oy;
        GEBool bOnScreen = pl.bOnScreen;
        int x = static_cast<int>(ox), y = static_cast<int>(oy);
        Image(pDC, w.iEntry >= 0 ? EntryImage(g_arrEntries[w.iEntry]) : EImage_Ready + w.iKind, x - s / 2, y - s,
              x + s / 2, y);
        int iCount = qml::WorldCount(w.iMore);
        if (qml::CountShown(iCount)) // 1.13.41: several quests at this NPC - the number, as on the map
        {
            wchar_t buf[16];
            swprintf_s(buf, L"%d", iCount);
            int tx = x + s / 2 - 6, ty = y - s / 2;
            for (int d = 0; d < 4; ++d)
                Text(pDC, g_uFontWorld, buf, tx + (d & 1 ? 1 : -1), ty + (d & 2 ? 1 : -1),
                     bCFloatAlphaColor(0.0f, 0.0f, 0.0f, 1.0f));
            Text(pDC, g_uFontWorld, buf, tx, ty, bCFloatAlphaColor(1.0f, 1.0f, 1.0f, 1.0f));
        }
        GEBool bText = g_Settings.iWorldText == 1
                           ? (bOnScreen ? i == iLook : GETrue)
                           : qml::WorldTextShown(g_Settings.iWorldText, bOnScreen != GEFalse, ox, oy, fCx, fCy, fLookR);
        if (!bText)
            continue;
        wchar_t strDist[32];
        qml::FormatDistance(w.fDist, strDist, 32);
        std::wstring strLabel;
        if (bOnScreen)
        {
            strLabel = g_arrEntries[w.iEntry].strAction + L"  " + strDist;
            if (w.iMore)
            {
                wchar_t buf[16];
                swprintf_s(buf, L"  (+%d)", w.iMore);
                strLabel += buf;
            }
        }
        else
            strLabel = g_arrEntries[w.iEntry].strNpc + L"  " + strDist;
        int tw = TextWidth(pDC, g_uFontWorld, strLabel);
        int tx = std::max(2, std::min(W - tw - 6, x - tw / 2));
        OutlinedText(pDC, g_uFontWorld, strLabel, tx, y + 2, iWorldLineH,
                     w.iEntry >= 0 && qml::EntryGrey(g_arrEntries[w.iEntry].bDone, g_arrEntries[w.iEntry].bLater)
                         ? bCFloatAlphaColor(0.7f, 0.7f, 0.7f, 1.0f)
                                                                   : g_arrKindColor[w.iKind]);
    }
}

void OnPaintImpl(CFFGFCWnd *a_pWnd)
{
    // not while the engine starts up or shuts down (1.0.1 log: 3 access violations right at game exit)
    if (!eCApplication::IsEngineCreated() || !eCApplication::IsInitialised())
    {
        g_bOpen = GEFalse; // nothing to resume any more
        g_bRestorePending = GEFalse;
        return;
    }
    // Frames: the GUI paints all its windows back to back, then the 3D scene of the next frame takes milliseconds.
    // So a paint that comes more than 1 ms after the end of the previous one starts a new frame (1.1.1 log: the
    // windows with ID -1 are several containers per frame, not the frame start, so input ran several times and
    // HUD windows painted over the map). The map is drawn after the last window of the frame, counted in the
    // previous frame; if more windows follow, it is drawn again (at most twice).
    LARGE_INTEGER Now;
    ::QueryPerformanceCounter(&Now);
    GEBool bNewFrame = g_llLastPaintEnd == 0 || static_cast<double>(Now.QuadPart - g_llLastPaintEnd) > g_dTicksPerMs;
    if (bNewFrame)
    {
        g_iPrevChildren = g_iChildren;
        g_iChildren = 0;
        g_bDrawnThisFrame = GEFalse;
        g_iRedraws = 0;
        CFFGFCWnd *pDesktop = a_pWnd->GetDesktopWindow();
        Frame(pDesktop ? pDesktop : a_pWnd);
    }
    ++g_iChildren;
    if (g_bOpen)
    {
        GEBool bDraw = GEFalse;
        if (!g_bDrawnThisFrame)
            bDraw = g_iPrevChildren <= 0 || g_iChildren >= g_iPrevChildren;
        else if (g_iRedraws < 2)
        {
            ++g_iRedraws;
            bDraw = GETrue;
            static int s_iLoggedLate = 0;
            if (s_iLoggedLate < 10)
            {
                ++s_iLoggedLate;
                Log("paint: window 0x%X painted after the map (window %d, previous frame %d)", a_pWnd->GetDlgCtrlID(),
                    g_iChildren, g_iPrevChildren);
            }
        }
        if (bDraw)
        {
            CFFGFCWnd *pDesktop = a_pWnd->GetDesktopWindow();
            DrawMap(pDesktop ? pDesktop : a_pWnd);
            g_bDrawnThisFrame = GETrue;
        }
    }
    else if (g_bWorldOn && !g_bDrawnThisFrame && (g_iPrevChildren <= 0 || g_iChildren >= g_iPrevChildren))
    {
        CFFGFCWnd *pDesktop = a_pWnd->GetDesktopWindow();
        DrawWorld(pDesktop ? pDesktop : a_pWnd);
        g_bDrawnThisFrame = GETrue;
    }
    ::QueryPerformanceCounter(&Now);
    g_llLastPaintEnd = Now.QuadPart;
}

// 1.13.45: a C++ string cannot live in the __try function - logged from here
void LogPaintException(unsigned long a_uCode)
{
    Log("paint: exception 0x%08X (%d in a row, off at %d) at %s", a_uCode, g_iPaintExceptions, MAX_EXCEPTIONS,
        qml::StageText(g_strStage, g_strStageAfter).c_str());
}

void OnPaintGuarded(CFFGFCWnd *a_pWnd)
{
    __try
    {
        OnPaintImpl(a_pWnd);
        if ((g_bOpen || g_bWorldOn) && g_iPaintExceptions && ++g_uCleanFrames >= 600)
        {
            g_iPaintExceptions = 0;
            g_uCleanFrames = 0;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        ++g_iPaintExceptions;
        g_uCleanFrames = 0;
        LogPaintException(GetExceptionCode());
        CloseGuarded();
        if (g_iPaintExceptions >= MAX_EXCEPTIONS)
        {
            g_bActive = GEFalse;
            Log("paint: too many exceptions - QuestMarkers switched off until the game is restarted");
        }
    }
}

// --- hooks ---------------------------------------------------------------------------------------------------------

GEU32 SafeWindowId(CFFGFCWnd *a_pWnd)
{
    __try
    {
        return a_pWnd->GetDlgCtrlID();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

// While the map is open, the HUD windows (compass 1.2.1 screenshot, stamina bar ...) are not painted at all:
// their OnPaint, and with it every OnPaint hook of other mods (bar numbers, ResistanceHUD ...), is skipped.
// The containers with ID -1 still paint. This hook is installed after all script DLLs are loaded (see Process),
// so it is the outermost one and the others are really skipped.
GEU32 g_arrHiddenIds[32] = {};
int g_iHiddenIds = 0;

void NoteHidden(GEU32 a_uId)
{
    for (int i = 0; i < g_iHiddenIds; ++i)
        if (g_arrHiddenIds[i] == a_uId)
            return;
    if (g_iHiddenIds < 32)
    {
        g_arrHiddenIds[g_iHiddenIds++] = a_uId;
        Log("hud: window 0x%X hidden while the map is open", a_uId);
    }
}

CFFGFCWnd *g_arrHudParents[8] = {};
int g_iHudParents = 0;
CFFGFCWnd *g_arrHiddenWnds[64] = {};
int g_iHiddenWnds = 0;

void NoteHudParent(CFFGFCWnd *a_pWnd)
{
    __try
    {
        CFFGFCWnd *pParent = a_pWnd->GetParentWindow();
        if (!pParent || pParent == a_pWnd->GetDesktopWindow())
            return;
        for (int i = 0; i < g_iHudParents; ++i)
            if (g_arrHudParents[i] == pParent)
                return;
        if (g_iHudParents < 8)
            g_arrHudParents[g_iHudParents++] = pParent;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

char const *RttiName(void const *a_pObject)
{
    __try
    {
        void const *const *pVtbl = *static_cast<void const *const *const *>(a_pObject);
        GEU32 const *pCol = static_cast<GEU32 const *>(pVtbl[-1]);
        char const *pTd = reinterpret_cast<char const *>(static_cast<uintptr_t>(pCol[3]));
        return pTd + 8;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return "?";
    }
}

void HideHudWindows()
{
    __try
    {
        for (int p = 0; p < g_iHudParents; ++p)
            for (GEU32 uId = 0x4F80; uId < 0x5060; ++uId)
            {
                CFFGFCWnd *w = g_arrHudParents[p]->GetDlgItem(uId);
                if (!w || !w->IsWindowVisible() || g_iHiddenWnds >= 64)
                    continue;
                GEBool bKnown = GEFalse; // the game showed it again: hide, but remember once
                for (int i = 0; i < g_iHiddenWnds && !bKnown; ++i)
                    bKnown = g_arrHiddenWnds[i] == w;
                if (bKnown)
                {
                    w->ShowWindow(GEFalse);
                    continue;
                }
                w->ShowWindow(GEFalse);
                g_arrHiddenWnds[g_iHiddenWnds++] = w;
                static int s_iLogged = 0;
                if (s_iLogged < 30)
                {
                    ++s_iLogged;
                    Log("hud: hid window 0x%X (%s) while the map is open", uId, RttiName(w));
                }
            }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("hud: exception while hiding HUD windows");
    }
}

void ShowHudWindows()
{
    __try
    {
        for (int i = 0; i < g_iHiddenWnds; ++i)
            g_arrHiddenWnds[i]->ShowWindow(GETrue);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("hud: exception while showing HUD windows again");
    }
    g_iHiddenWnds = 0;
}

// The detours' logic, shared by the single DLL and the hot-reload core (QM_CORE), whose loader owns the hooks.
// true = the window's own OnPaint is skipped (a HUD window while the map is open)
GEBool PaintPre(CFFGFCWnd *a_pThis)
{
    if (g_bActive && g_bOpen && g_Settings.bHideHud && a_pThis)
    {
        GEU32 uId = SafeWindowId(a_pThis);
        if (uId != static_cast<GEU32>(-1))
        {
            NoteHidden(uId);
            NoteHudParent(a_pThis);
            return GETrue;
        }
    }
    return GEFalse;
}

void PaintPost(CFFGFCWnd *a_pThis)
{
    if (g_bActive && a_pThis)
        OnPaintGuarded(a_pThis);
}

GEBool IsWheel(eCInpShared::eSInputMessage const &a_Msg);

// While the window is open the wheel must not reach the camera / GUI (same as Script_ItemMap).
GEBool BlockSessionMouse(eCInpShared::eSInputMessage const &a_Msg)
{
    return g_bOpen && (IsWheel(a_Msg) || (a_Msg.m_InputDevice == eCInpShared::eSInputMessage::eEInputDevice_Mouse &&
                                          (static_cast<int>(a_Msg.m_Offset.m_MouseOffset) & 0xFF) ==
                                              eCInpShared::eEMouseOffset_Button1)); // right button: our "back"
}

GEBool BlockGuiMouse(eCInpShared::eSInputMessage const &a_Msg)
{
    return g_bOpen && IsWheel(a_Msg);
}

GEBool BlockCamera()
{
    return g_bOpen;
}

// settings, keys, small map: everything of the start that is not a hook
void InitCore()
{
    LARGE_INTEGER Freq;
    ::QueryPerformanceFrequency(&Freq);
    g_dTicksPerMs = static_cast<double>(Freq.QuadPart) / 1000.0;
    ReadSettings();
    LoadHidden();
    ResolveKeys();
    MakeSmallMapIfNeeded();
}

#ifndef QM_CORE
mCFunctionHook Hook_OnPaint;
void GE_STDCALL OnPaint(CFFGFCWnd *a_pThis)
{
    if (!PaintPre(a_pThis))
        Hook_OnPaint.GetOriginalFunction(&OnPaint)(a_pThis);
    PaintPost(a_pThis);
}

// The OnPaint hook is installed on the first gCSession::Process, when every script DLL has run its ScriptInit and
// hooked OnPaint itself: a hook installed later runs first (outermost).
mCFunctionHook Hook_Process;
GEBool g_bPaintHookTried = GEFalse;
GEBool InstallPaintHook();
void GE_STDCALL Process(gCSession *a_pThis)
{
    if (!g_bPaintHookTried)
    {
        g_bPaintHookTried = GETrue;
        g_bActive = InstallPaintHook();
    }
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
}

#endif

GEBool IsWheel(eCInpShared::eSInputMessage const &a_Msg)
{
    if (a_Msg.m_InputDevice != eCInpShared::eSInputMessage::eEInputDevice_Mouse)
        return GEFalse;
    int iOffset = static_cast<int>(a_Msg.m_Offset.m_MouseOffset) & 0xFF;
    return iOffset == eCInpShared::eEMouseOffset_PositionZ || iOffset == eCInpShared::eEMouseOffset_PositionZPositive ||
           iOffset == eCInpShared::eEMouseOffset_PositionZNegative;
}

#ifndef QM_CORE
mCFunctionHook Hook_SessionOnMouse;
GEInt GE_STDCALL SessionOnMouse(gCSession *a_pThis, eCInpShared::eSInputMessage const &a_Msg)
{
    if (BlockSessionMouse(a_Msg))
        return 0; // wheel: our zoom; right button: our "back", not the game's
    return Hook_SessionOnMouse.GetOriginalFunction(&SessionOnMouse)(a_pThis, a_Msg);
}

mCFunctionHook Hook_GuiOnMouse;
GEInt GE_STDCALL GuiOnMouse(eCGUIManager *a_pThis, eCInpShared::eSInputMessage const &a_Msg)
{
    if (BlockGuiMouse(a_Msg))
        return 0;
    return Hook_GuiOnMouse.GetOriginalFunction(&GuiOnMouse)(a_pThis, a_Msg);
}

mCFunctionHook Hook_CameraOnAction;
GEInt GE_STDCALL CameraOnAction(gCCameraAI_PS *a_pThis, eCInpShared::eSGameKeyMessage const &a_Msg)
{
    if (BlockCamera())
        return 0;
    return Hook_CameraOnAction.GetOriginalFunction(&CameraOnAction)(a_pThis, a_Msg);
}

template <typename F>
GEBool HookExport(mCFunctionHook &a_Hook, char const *a_strDll, char const *a_strName, F a_pDetour)
{
    HMODULE h = ::GetModuleHandleA(a_strDll);
    GELPVoid p = h ? reinterpret_cast<GELPVoid>(::GetProcAddress(h, a_strName)) : nullptr;
    if (!p || !a_Hook.Prepare(p, a_pDetour).ThisCall().Hook())
    {
        Log("install: hook %s!%s FAILED", a_strDll, a_strName);
        return GEFalse;
    }
    return GETrue;
}

GEBool InstallPaintHook()
{
    if (!HookExport(Hook_OnPaint, "GFC.dll", "?OnPaint@CFFGFCWnd@@UAEXXZ", &OnPaint))
        return GEFalse;
    Log("install: OnPaint hooked after all script DLLs were loaded");
    return GETrue;
}

void Install()
{
    InitCore();
    if (!HookExport(Hook_Process, "Game.dll", "?Process@gCSession@@UAEXXZ", &Process))
    {
        // fallback: hook now (other mods' OnPaint hooks installed after this one may then paint over the map)
        g_bPaintHookTried = GETrue;
        if (!InstallPaintHook())
            return;
        g_bActive = GETrue;
    }
    GEBool bMouse =
        HookExport(Hook_SessionOnMouse, "Game.dll", "?OnMouse@gCSession@@MAEHABUeSInputMessage@eCInpShared@@@Z",
                   &SessionOnMouse) &
        HookExport(Hook_GuiOnMouse, "Engine.dll", "?OnMouse@eCGUIManager@@UAEHABUeSInputMessage@eCInpShared@@@Z",
                   &GuiOnMouse) &
        HookExport(Hook_CameraOnAction, "Game.dll",
                   "?OnAction@gCCameraAI_PS@@UAEHABUeSGameKeyMessage@eCInpShared@@@Z", &CameraOnAction);
    Log("install: ok%s%s", bMouse ? "" : " (some input hooks missing: the wheel may also move the camera)",
        g_Settings.bEnabled ? "" : " (Enabled=false: hotkey does nothing)");
}

#endif // !QM_CORE

#ifdef QM_CORE
// unload: the map closed (game resumed, HUD shown), engine objects made with this DLL's code deleted
void ShutdownCore()
{
    CloseGuarded();
    if (g_hSmallMapThread)
    {
        ::WaitForSingleObject(g_hSmallMapThread, 30000);
        ::CloseHandle(g_hSmallMapThread);
        g_hSmallMapThread = nullptr;
    }
    __try
    {
        for (int i = 0; i < EImage_Count; ++i)
        {
            delete g_arrImages[i];
            g_arrImages[i] = nullptr;
        }
        delete g_pMap;
        g_pMap = nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("reload: exception while freeing images");
    }
    Log("reload: core " QM_VERSION " shut down (fonts %u %u %u stay with the GUI)", g_uFont, g_uFontBold, g_uFontBig);
}
#endif

} // namespace

#ifdef QM_CORE
// --- hot-reload core: called by the dev loader (QuestMarkersLoader.cpp), which owns the hooks ------------------------
extern "C" {
__declspec(dllexport) char const *__cdecl QM_Init(QMLogFn a_pfnLog, int a_bActive)
{
    g_pfnHostLog = a_pfnLog;
    g_bActive = a_bActive ? GETrue : GEFalse;
    Log("core " QM_VERSION " loaded (built " __DATE__ " " __TIME__ ")");
    InitCore();
    return QM_VERSION;
}
__declspec(dllexport) void __cdecl QM_Shutdown()
{
    ShutdownCore();
    g_pfnHostLog = nullptr;
}
__declspec(dllexport) void __cdecl QM_SetActive(int a_bActive)
{
    g_bActive = a_bActive ? GETrue : GEFalse;
}
__declspec(dllexport) int __cdecl QM_PaintPre(CFFGFCWnd *a_pWnd)
{
    return PaintPre(a_pWnd) ? 1 : 0;
}
__declspec(dllexport) void __cdecl QM_PaintPost(CFFGFCWnd *a_pWnd)
{
    PaintPost(a_pWnd);
}
__declspec(dllexport) int __cdecl QM_BlockSessionMouse(eCInpShared::eSInputMessage const *a_pMsg)
{
    return BlockSessionMouse(*a_pMsg) ? 1 : 0;
}
__declspec(dllexport) int __cdecl QM_BlockGuiMouse(eCInpShared::eSInputMessage const *a_pMsg)
{
    return BlockGuiMouse(*a_pMsg) ? 1 : 0;
}
__declspec(dllexport) int __cdecl QM_BlockCamera()
{
    return BlockCamera() ? 1 : 0;
}
}
#else
extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("QuestMarkers.log", "w");
    Log("Script_QuestMarkers " QM_VERSION);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}
#endif

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}

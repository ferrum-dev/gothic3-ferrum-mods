// QuestMarkersLogic.h - engine-free logic of Script_QuestMarkers (standard C++ only), tested by
// tests\QuestMarkersLogicTest.cpp.
#pragma once

#include <algorithm>
#include <cwchar>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>

namespace qml
{

// map view: zoom (1 = whole map fits) and the map point (0..1) in the middle of the map area
struct SView
{
    float fZoom;
    float fU, fV;
};

float const kMinZoom = 1.0f;
float const kMaxZoom = 12.0f;
float const kPlayerZoom = 4.0f; // "to me": at least this close (a few towns on screen)

inline SView Clamp(SView a_View)
{
    a_View.fZoom = std::max(kMinZoom, std::min(kMaxZoom, a_View.fZoom));
    a_View.fU = std::max(0.0f, std::min(1.0f, a_View.fU));
    a_View.fV = std::max(0.0f, std::min(1.0f, a_View.fV));
    return a_View;
}

// "to me": the point in the middle; zoom in to a_fMinZoom, but never zoom out (closer views stay)
inline SView ViewOnPoint(SView const &a_Current, float a_fU, float a_fV, float a_fMinZoom = kPlayerZoom)
{
    SView View = {std::max(a_Current.fZoom, a_fMinZoom), a_fU, a_fV};
    return Clamp(View);
}

inline bool InRect(int a_iX, int a_iY, int a_iL, int a_iT, int a_iR, int a_iB)
{
    return a_iB > a_iT && a_iX >= a_iL && a_iX <= a_iR && a_iY >= a_iT && a_iY <= a_iB;
}

// edge of a key or button: true only in the frame it goes down
inline bool Pressed(bool a_bDown, bool &a_bWasDown)
{
    bool bPressed = a_bDown && !a_bWasDown;
    a_bWasDown = a_bDown;
    return bPressed;
}

// --- world markers (1.9.0) ------------------------------------------------------------------------------------------

// game units are centimetres: "35 м", "1,2 км" (a_strOut gets at most a_iSize wide chars)
inline void FormatDistance(float a_fUnits, wchar_t *a_strOut, int a_iSize)
{
    float fM = a_fUnits / 100.0f;
    if (fM < 0)
        fM = 0;
    if (fM < 1000.0f)
        swprintf(a_strOut, a_iSize, L"%d м", static_cast<int>(fM + 0.5f));
    else
    {
        int iTenths = static_cast<int>(fM / 100.0f + 0.5f); // km * 10
        swprintf(a_strOut, a_iSize, L"%d,%d км", iTenths / 10, iTenths % 10);
    }
}

// 1.13.4: an entry of a focused quest is shown only when its layer / target group is on - the user switched off
// "В процессе", focused a kill target and still saw the quest's yellow "talk to" markers in the world.
// a_bQuestAnyLayerOn: some entry of that quest passes the layers; if none does, the whole quest is shown (a focus never
// gives an empty map). a_bLayerOn already says no for a hidden quest outside the "hidden" view.
inline bool FocusShown(bool a_bInFocus, bool a_bLayerOn, bool a_bQuestAnyLayerOn)
{
    return a_bInFocus && (a_bLayerOn || !a_bQuestAnyLayerOn);
}

// 1.13.11: a clicked list line shows only its NPC (map, list, world); a second click on that line opens the whole
// quest again. "Сила предков": click on Ratgar still showed Kert and Krushar.
inline bool PinShown(bool a_bPinSet, bool a_bSameNpc)
{
    return !a_bPinSet || a_bSameNpc;
}

// 1.13.15: "already talked" entries (talks of a running quest the player has chosen) are shown only for the quest in
// focus - "where are the furnace helpers?" (all already talked to); never counted. 1.13.16: in the world too (the
// focused quest only - Thorald had no marker there)
inline bool DoneShown(bool a_bDone, bool a_bQuestInFocus)
{
    return !a_bDone || a_bQuestInFocus;
}

// what a click on a list line does: 0 = focus its quest + pin its NPC, 1 = unpin (whole quest again)
inline int LineClickAction(bool a_bOnlyThisQuestFocused, bool a_bPinnedThisNpc)
{
    return a_bOnlyThisQuestFocused && a_bPinnedThisNpc ? 1 : 0;
}

// which entries get a marker in the world: a quest chosen on the map (focus) at any distance (its switched-on layers,
// see FocusShown), otherwise the layers that are switched on, within the radius
inline bool WorldShown(bool a_bFocusSet, bool a_bInFocus, bool a_bLayerOn, float a_fDist, float a_fRadius,
                       bool a_bQuestAnyLayerOn = false)
{
    if (a_bFocusSet)
        return FocusShown(a_bInFocus, a_bLayerOn, a_bQuestAnyLayerOn);
    return a_bLayerOn && a_fDist <= a_fRadius;
}

// 1.11.1: does a quest owner / target get an entry (map, list, world)? An NPC switched off (IsEnabled false) is not
// in the world: not in the story yet or never (LTM NPC_Uve in Kap Dun, report 2026-12-11: "these NPCs don't exist").
// Things (holy fire, blessed cups at the altar) are disabled on purpose and stay.
inline bool OwnerShown(bool a_bNpc, bool a_bEnabled)
{
    return !a_bNpc || a_bEnabled;
}

// quest data in the world is collected again after a_uPeriod ms, or at once when a page (dialogue, trade,
// inventory ...) was open since the last collection - that is where quests change
inline bool NeedCollect(unsigned long a_uNow, unsigned long a_uLast, unsigned long a_uPeriod, bool a_bNever,
                        bool a_bPageSeen)
{
    return a_bNever || a_bPageSeen || a_uNow - a_uLast >= a_uPeriod;
}

// A projected point: on screen -> stays; off screen or behind the camera -> pinned to the edge of the rectangle,
// in the direction from the centre (behind the camera the projection is mirrored, so the direction is turned).
// Returns true when the point is on screen.
inline bool PinToEdge(float a_fX, float a_fY, bool a_bInFront, float a_fL, float a_fT, float a_fR, float a_fB,
                      float &a_fOutX, float &a_fOutY)
{
    if (a_bInFront && a_fX >= a_fL && a_fX <= a_fR && a_fY >= a_fT && a_fY <= a_fB)
    {
        a_fOutX = a_fX;
        a_fOutY = a_fY;
        return true;
    }
    float fCx = (a_fL + a_fR) / 2, fCy = (a_fT + a_fB) / 2;
    float dx = a_fX - fCx, dy = a_fY - fCy;
    if (!a_bInFront)
    {
        dx = -dx;
        dy = -dy;
        // straight behind: show it at the bottom
        if (dx * dx + dy * dy < 1e-6f)
            dy = 1.0f;
        // behind the camera: always at the bottom half of the edge, the player has to turn round
        if (dy < 0)
            dy = -dy;
    }
    if (dx * dx + dy * dy < 1e-6f)
        dy = 1.0f;
    float fHalfW = (a_fR - a_fL) / 2, fHalfH = (a_fB - a_fT) / 2;
    float fScaleX = dx != 0 ? fHalfW / (dx < 0 ? -dx : dx) : 1e30f;
    float fScaleY = dy != 0 ? fHalfH / (dy < 0 ? -dy : dy) : 1e30f;
    float fScale = fScaleX < fScaleY ? fScaleX : fScaleY;
    a_fOutX = fCx + dx * fScale;
    a_fOutY = fCy + dy * fScale;
    return false;
}

// 1.9.1: where a world marker goes, from its view-space coordinates (D3D row vectors: x right, y up, z forward)
// and the projection scales fx, fy (proj[0][0], proj[1][1]), on a W x H screen; pinned inside l, t, r, b.
// In front and inside -> the projected point (true). Otherwise the edge in the direction of the target, taken from
// the coordinates NOT divided by z: the projected point flips over when the target passes the side of the camera
// (z through 0), that was the 1.9.0 bug "left edge, turn left -> right edge". Behind the camera the direction is
// pushed down by -z, so a target straight behind sits at the bottom, and it is continuous at z = 0.
inline bool PlaceFromView(float a_fVX, float a_fVY, float a_fVZ, float a_fFX, float a_fFY, float a_fW, float a_fH,
                          float a_fL, float a_fT, float a_fR, float a_fB, float &a_fOutX, float &a_fOutY)
{
    float const kNear = 1.0f; // cm
    if (a_fVZ > kNear)
    {
        float sx = (a_fVX * a_fFX / a_fVZ + 1.0f) * 0.5f * a_fW;
        float sy = (1.0f - a_fVY * a_fFY / a_fVZ) * 0.5f * a_fH;
        if (sx >= a_fL && sx <= a_fR && sy >= a_fT && sy <= a_fB)
        {
            a_fOutX = sx;
            a_fOutY = sy;
            return true;
        }
    }
    float dx = a_fVX * a_fFX * 0.5f * a_fW;
    float dy = -a_fVY * a_fFY * 0.5f * a_fH;
    if (a_fVZ < 0)
        dy += -a_fVZ * a_fFY * 0.5f * a_fH;
    float fLen = std::sqrt(dx * dx + dy * dy);
    if (fLen < 1e-6f)
        dx = 0, dy = 1.0f, fLen = 1.0f;
    float fFar = 1e6f / fLen;
    PinToEdge((a_fL + a_fR) / 2 + dx * fFar, (a_fT + a_fB) / 2 + dy * fFar, true, a_fL, a_fT, a_fR, a_fB, a_fOutX,
              a_fOutY);
    return false;
}

// 1.9.2: text of a world marker. a_iMode: 0 never (icons only), 1 when looked at, 2 always. Looked at = the
// marker is on screen within a_fRadius of the screen centre (where the camera points). Pinned to the edge: the text
// says which way and how far, shown unless the mode is "never".
inline bool WorldTextShown(int a_iMode, bool a_bOnScreen, float a_fX, float a_fY, float a_fCx, float a_fCy,
                           float a_fRadius)
{
    if (a_iMode <= 0)
        return false;
    if (a_iMode >= 2 || !a_bOnScreen)
        return true;
    float dx = a_fX - a_fCx, dy = a_fY - a_fCy;
    return dx * dx + dy * dy <= a_fRadius * a_fRadius;
}

// --- search on the map (1.10.0) ------------------------------------------------------------------------------------
// lower case for Latin and Cyrillic, ё = е (a player types "е")
inline wchar_t SearchFold(wchar_t c)
{
    if (c >= L'A' && c <= L'Z')
        return static_cast<wchar_t>(c + 32);
    if (c >= 0x0410 && c <= 0x042F) // А..Я
        return static_cast<wchar_t>(c + 0x20);
    if (c == 0x0401 || c == 0x0451) // Ё ё
        return 0x0435;
    return c;
}

inline std::wstring SearchFoldAll(std::wstring const &a_str)
{
    std::wstring r(a_str);
    for (wchar_t &c : r)
        c = SearchFold(c);
    return r;
}

// every word of the query is found somewhere in the text ("гиен охот" finds "Охота на гиену")
inline bool SearchMatch(std::wstring const &a_strQuery, std::wstring const &a_strText)
{
    std::wstring q = SearchFoldAll(a_strQuery), t = SearchFoldAll(a_strText);
    size_t i = 0;
    bool bAny = false;
    while (i < q.size())
    {
        while (i < q.size() && q[i] == L' ')
            ++i;
        size_t j = i;
        while (j < q.size() && q[j] != L' ')
            ++j;
        if (j > i)
        {
            bAny = true;
            if (t.find(q.substr(i, j - i)) == std::wstring::npos)
                return false;
        }
        i = j;
    }
    return bAny;
}

// editing the query: a typed character (0 = none) or Backspace; returns true when it changed
inline bool EditQuery(std::wstring &a_strQuery, wchar_t a_cTyped, bool a_bBackspace, size_t a_uMax = 40)
{
    if (a_bBackspace)
    {
        if (a_strQuery.empty())
            return false;
        a_strQuery.pop_back();
        return true;
    }
    if (a_cTyped < 0x20 || a_strQuery.size() >= a_uMax)
        return false;
    if (a_cTyped == L' ' && (a_strQuery.empty() || a_strQuery.back() == L' '))
        return false;
    a_strQuery += a_cTyped;
    return true;
}

// screen pixels of the engine (render resolution) -> GUI desktop units (Script_FontScale may scale the GUI)
inline float ToGui(float a_fPixels, int a_iGuiSize, int a_iEngineSize)
{
    return a_iEngineSize > 0 ? a_fPixels * a_iGuiSize / a_iEngineSize : a_fPixels;
}

// --- what to do at a marker (1.9.0) ---------------------------------------------------------------------------------

// marker kinds, same order as EKind in Script_QuestMarkers.cpp (checked there by static_assert)
enum EActKind
{
    EAct_Ready,
    EAct_Blocked,
    EAct_Running,
    EAct_Target,
    EAct_Take
};

// quest types (gEQuestType of the game)
enum EActQuestType
{
    EQT_HasItems = 0,
    EQT_Report = 1,
    EQT_Kill = 2,
    EQT_Defeat = 3,
    EQT_DriveAway = 4,
    EQT_Arena = 5,
    EQT_BringNpc = 6,
    EQT_FollowNpc = 7,
    EQT_EnterArea = 8,
    EQT_FreeEnclave = 10,
    EQT_Plunder = 11,
    EQT_Sparring = 12,
    EQT_SpellCast = 13
};

// the words before the NPC's name: "убить" + " Кнут"; a_bDestination = the quest's DestinationEntity
// (where to bring / follow someone), not one of its DeliveryEntities
inline wchar_t const *ActionPrefix(int a_iKind, int a_iQuestType, bool a_bDestination)
{
    switch (a_iKind)
    {
    case EAct_Ready:
        return L"сдать квест:";
    case EAct_Blocked:
        return L"за наградой / продолжением к";
    case EAct_Running:
        return L"поговорить с";
    case EAct_Take:
        return L"взять квест у";
    default:
        break;
    }
    if (a_bDestination)
        return a_iQuestType == EQT_FollowNpc ? L"дойти до" : L"привести к";
    switch (a_iQuestType)
    {
    case EQT_Report:
        return L"найти и поговорить с";
    case EQT_Kill:
        return L"убить";
    case EQT_Defeat:
        return L"победить";
    case EQT_DriveAway:
        return L"прогнать";
    case EQT_Arena:
        return L"победить на арене";
    case EQT_BringNpc:
        return L"привести";
    case EQT_FollowNpc:
        return L"следовать за";
    case EQT_EnterArea:
        return L"дойти до";
    case EQT_FreeEnclave:
        return L"освободить";
    case EQT_Plunder:
        return L"ограбить";
    case EQT_Sparring:
        return L"победить в поединке";
    case EQT_SpellCast:
        return L"применить заклинание к";
    default:
        return L"цель:";
    }
}

// icon of a quest target (1.12.0): what to do there; ETI_Generic = the old crosshair
enum ETargetIcon
{
    ETI_Generic,
    ETI_Kill,    // skull
    ETI_Fight,   // crossed swords: defeat, arena, sparring
    ETI_Drive,   // runner: drive away
    ETI_Escort,  // two people: the NPC to bring / to follow
    ETI_Place,   // flag: where to bring someone / where to go
    ETI_Talk,    // speech bubble: find and talk
    ETI_Item,    // gem: an item lying or held (HasItems, find list)
    ETI_Plunder, // money bag
    ETI_Free,    // castle: free an enclave
    ETI_Spell,   // sparkles
    ETI_Count
};

inline int TargetIcon(int a_iQuestType, bool a_bDestination)
{
    if (a_bDestination)
        return ETI_Place;
    switch (a_iQuestType)
    {
    case EQT_HasItems:
        return ETI_Item;
    case EQT_Report:
        return ETI_Talk;
    case EQT_Kill:
        return ETI_Kill;
    case EQT_Defeat:
    case EQT_Arena:
    case EQT_Sparring:
        return ETI_Fight;
    case EQT_DriveAway:
        return ETI_Drive;
    case EQT_BringNpc:
    case EQT_FollowNpc:
        return ETI_Escort;
    case EQT_EnterArea:
        return ETI_Place;
    case EQT_FreeEnclave:
        return ETI_Free;
    case EQT_Plunder:
        return ETI_Plunder;
    case EQT_SpellCast:
        return ETI_Spell;
    default:
        return ETI_Generic;
    }
}

// 1.13.1: "find and talk to X" (Report quest) only when X has a talk of that quest the player can have now -
// hidden technical quests (AsaruRuinTeleport, NomadsLiveInBraga: no journal title, Asaru only trains) have none
// 1.13.2: only for quests without a journal title - real Report quests are solved by any talk with the NPC
// (1.13.1 hid 40 targets, "Война за Нордмар" -> Lee among them)
inline bool ReportTargetShown(int a_iQuestType, bool a_bTargetHasTalk, bool a_bHasTitle)
{
    return a_iQuestType != EQT_Report || a_bTargetHasTalk || a_bHasTitle;
}

// 1.12.2: a talk after a solved quest ("reward / continuation") that is only a menu node (gEInfoType_Parent = 4)
// is not a marker: its children (Augustino_04 "about mushrooms" -> three repeatable trades) get their own entries
// when they are real talks, and trades are left out
inline bool AfterQuestTalkShown(int a_iInfoType)
{
    return a_iInfoType != 4;
}

// 1.13.5: a quest offer (cond Open/Activator/Ready) that is a menu node (type Parent = 4) is an offer only when a talk
// under it belongs to the same quest (Kirk_FindTempleKey). Larson's smelting menu TR_Larson_SmeltingMainParent_01
// carries Quest=Ingvar_OreSmith in the data but holds only smelting trades: "взять квест у Ларсон" with no such talk.
inline bool OfferShown(int a_iInfoType, bool a_bChildOfSameQuest)
{
    return a_iInfoType != 4 || a_bChildOfSameQuest;
}

// 1.13.7: an ordinary talk (cond General) carrying a not yet started quest offers it - the engine starts the quest
// when the talk is chosen (ARP knights, Hanson_DeerPlateau: no RunQuest anywhere). Used only for quests with no
// offer talk (Open/Activator/Ready) the player can have now, so quests that have one keep their own offer marker.
// 1.13.8: "can have now", not "in the data" - Hanson_BringFur's Activator talk needs Hanson_Outdoor and was blocking.
inline bool GeneralOfferShown(bool a_bQuestHasOfferTalk, bool a_bGiven, bool a_bPermanent, bool a_bReachable)
{
    return !a_bQuestHasOfferTalk && (!a_bGiven || a_bPermanent) && a_bReachable;
}

// target groups (1.12.1): ini names of the icons, hidden groups as bits, "only this group"
inline char const *TargetKey(int a_iTgt)
{
    static char const *const s_arrKey[ETI_Count] = {"other", "kill",  "fight",   "drive", "escort", "place",
                                                    "talk",  "item",  "plunder", "free",  "spell"};
    return a_iTgt >= 0 && a_iTgt < ETI_Count ? s_arrKey[a_iTgt] : "";
}

// "kill, item" -> bits 1 << ETI_Kill | 1 << ETI_Item; case and spaces ignored, unknown words skipped
inline unsigned ParseTargetMask(char const *a_str)
{
    unsigned uMask = 0;
    std::string w;
    for (char const *p = a_str;; ++p)
    {
        char c = p ? *p : 0;
        if (c == ',' || c == ';' || c == ' ' || c == '\t' || c == 0)
        {
            for (int t = 0; t < ETI_Count && !w.empty(); ++t)
                if (w == TargetKey(t))
                    uMask |= 1u << t;
            w.clear();
            if (!c)
                break;
        }
        else
            w += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        if (!p)
            break;
    }
    return uMask;
}

inline std::string FormatTargetMask(unsigned a_uMask)
{
    std::string s;
    for (int t = 0; t < ETI_Count; ++t)
        if (a_uMask & (1u << t))
            s += (s.empty() ? "" : ",") + std::string(TargetKey(t));
    return s;
}

// is an entry shown by the group settings? a_iOnly >= 0: only targets of that group (hidden bits ignored);
// otherwise every non-target, and the targets whose group is not hidden
inline bool TargetGroupShown(bool a_bTarget, int a_iTgt, unsigned a_uHidden, int a_iOnly)
{
    if (a_iOnly >= 0)
        return a_bTarget && a_iTgt == a_iOnly;
    if (!a_bTarget)
        return true;
    return a_iTgt < 0 || a_iTgt >= ETI_Count || !(a_uHidden & (1u << a_iTgt));
}

// legend (1.12.0): rows of target icons right under the "targets" line. Items: 0..EAct_Take = layers, then
// "group" and "world"; a_iIconRows rows follow item EAct_Target.
inline int LegendRowOf(int a_iItem, int a_iIconRows)
{
    return a_iItem <= EAct_Target ? a_iItem : a_iItem + a_iIconRows;
}

// item under a legend row, -1 for an icon row (not clickable) or outside
inline int LegendItemAt(int a_iRow, int a_iIconRows, int a_iItems)
{
    if (a_iRow < 0 || a_iRow >= a_iItems + a_iIconRows)
        return -1;
    if (a_iRow <= EAct_Target)
        return a_iRow;
    if (a_iRow <= EAct_Target + a_iIconRows)
        return -1;
    return a_iRow - a_iIconRows;
}

// items of the given widths placed left to right, wrapping at a_iWidth; a_arrX / a_arrRow per item; returns rows
inline int FlowRows(std::vector<int> const &a_arrW, int a_iWidth, int a_iGap, std::vector<int> &a_arrX,
                    std::vector<int> &a_arrRow)
{
    a_arrX.assign(a_arrW.size(), 0);
    a_arrRow.assign(a_arrW.size(), 0);
    int x = 0, row = 0;
    for (size_t i = 0; i < a_arrW.size(); ++i)
    {
        if (x > 0 && x + a_arrW[i] > a_iWidth)
            x = 0, ++row;
        a_arrX[i] = x;
        a_arrRow[i] = row;
        x += a_arrW[i] + a_iGap;
    }
    return a_arrW.empty() ? 0 : row + 1;
}

inline std::wstring ActionText(int a_iKind, int a_iQuestType, bool a_bDestination, std::wstring const &a_strNpc)
{
    return std::wstring(ActionPrefix(a_iKind, a_iQuestType, a_bDestination)) + L" " + a_strNpc;
}

// --- quest items in the world (1.9.0) -------------------------------------------------------------------------------

// stable id of one item lying in the world (items have no unique name): template + position in metres
inline std::string ItemId(std::string const &a_strTemplateLower, float a_fX, float a_fZ)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "#%d_%d", static_cast<int>(a_fX / 100.0f), static_cast<int>(a_fZ / 100.0f));
    return a_strTemplateLower + buf;
}

// indices of the a_iMax smallest distances, nearest first
inline std::vector<int> Nearest(std::vector<float> const &a_arrDist, int a_iMax)
{
    std::vector<int> arr(a_arrDist.size());
    for (size_t i = 0; i < arr.size(); ++i)
        arr[i] = static_cast<int>(i);
    std::stable_sort(arr.begin(), arr.end(), [&](int a, int b) { return a_arrDist[a] < a_arrDist[b]; });
    if (static_cast<int>(arr.size()) > a_iMax)
        arr.resize(a_iMax < 0 ? 0 : a_iMax);
    return arr;
}

// an item in a chest / an NPC's inventory: "забрать Кубок у Каррипто", "найти Кубок (Сундук)"
// recipe templates are named It_Recipe_<product> (also in mods that follow the game's naming)
inline bool IsRecipeTemplate(char const *a_str)
{
    char const *p = "it_recipe";
    for (; *p; ++p, ++a_str)
        if (!*a_str || ((*a_str >= 'A' && *a_str <= 'Z') ? *a_str | 32 : *a_str) != *p)
            return false;
    return true;
}

// 1.11.0: Ini\QuestMarkers.find.txt - items the player looks for, one template per line ("It_Breastplate").
// "#" starts a comment, also after the name; spaces around are dropped; a UTF-8 BOM is skipped. "" = no item here.
inline std::string ParseFindLine(std::string a_strLine)
{
    if (a_strLine.size() >= 3 && static_cast<unsigned char>(a_strLine[0]) == 0xEF &&
        static_cast<unsigned char>(a_strLine[1]) == 0xBB && static_cast<unsigned char>(a_strLine[2]) == 0xBF)
        a_strLine.erase(0, 3);
    size_t h = a_strLine.find('#');
    if (h != std::string::npos)
        a_strLine.erase(h);
    auto Space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!a_strLine.empty() && Space(a_strLine.back()))
        a_strLine.pop_back();
    size_t b = 0;
    while (b < a_strLine.size() && Space(a_strLine[b]))
        ++b;
    a_strLine.erase(0, b);
    if (a_strLine.find(' ') != std::string::npos || a_strLine.find('\t') != std::string::npos)
        return std::string(); // a template name has no spaces
    return a_strLine;
}

// a talk without a quest in which the player hands over an item (1.10.0: the blessed fire cups for the knights -
// "Give(player|npc|It_FiremageCup_Blessed|1)", no quest, so no marker before)
// 1.10.0: one entry per NPC (the list row and the focus are that NPC: "Тордир — отдать Освященный кубок Огня")
inline std::wstring GiveAction(std::wstring const &a_strItem)
{
    return L"отдать " + a_strItem;
}

// 1.11.2: a giving talk without a quest is listed only when it is one-time. A permanent (repeatable) one is a trade
// dressed as a talk (TR_Runak_02_RunakMakeElemStoneAgain: golem heart -> elemental stone, any number of times).
inline bool GiveTalkShown(bool a_bPermanent)
{
    return !a_bPermanent;
}

// focus key of a giving talk: per item AND NPC, so a click on one knight shows only him
inline std::string GiveKey(std::string const &a_strItemLower, std::string const &a_strNpcLower)
{
    return "give:" + a_strItemLower + ":" + a_strNpcLower;
}

// script line Give(from|to|item|n): the player gives an item (not gold - paying a teacher or a bribe is not a task)
inline bool PlayerGivesItem(char const *a_strFrom, char const *a_strTo, char const *a_strItem)
{
    auto Eq = [](char const *a, char const *b) {
        if (!a)
            return false;
        for (; *a && *b; ++a, ++b)
            if ((*a | 32) != (*b | 32))
                return false;
        return !*a && !*b;
    };
    return Eq(a_strFrom, "player") && !Eq(a_strTo, "player") && a_strItem && *a_strItem && !Eq(a_strItem, "it_gold");
}

// a talk / turn-in that belongs to a thing, not an NPC (1.10.0: the holy fire blesses the fire cups)
inline std::wstring ThingAction(int a_iKind, std::wstring const &a_strThing)
{
    if (a_iKind == EAct_Ready)
        return L"сдать квест: " + a_strThing;
    return L"использовать: " + a_strThing;
}

// a_iStack: gEStackType of the item's stack - 0 normal, 1 treasure (plunder: dropped when the holder is beaten),
// 2 merchandise (a trader sells it; 1.9.1: hyena furs at Sanuyem, "he says nothing about a fur")
inline std::wstring HolderAction(bool a_bNpc, int a_iStack, std::wstring const &a_strItem, std::wstring const &a_strHolder)
{
    if (a_strItem.empty()) // 1.13.20: find list - the item is the row's title already, say only where
    {
        if (a_iStack == 2)
            return L"купить у " + a_strHolder;
        if (a_bNpc && a_iStack == 1)
            return L"победить " + a_strHolder + L" и забрать";
        if (a_bNpc)
            return L"забрать у " + a_strHolder;
        return L"лежит: " + a_strHolder;
    }
    if (a_iStack == 2)
        return L"купить " + a_strItem + L" у " + a_strHolder;
    if (a_bNpc && a_iStack == 1)
        return L"победить " + a_strHolder + L" и забрать " + a_strItem;
    if (a_bNpc)
        return L"забрать " + a_strItem + L" у " + a_strHolder;
    return L"найти " + a_strItem + L" (" + a_strHolder + L")";
}

// --- trophies (1.13.18) ----------------------------------------------------------------------------------------------
// A quest item that is nowhere (CNQ It_SnowTroll_Bone) comes from a treasure set a creature names in TreasureSet1..5:
// Trophy (2) = skinned off the dead creature, Plunder (0) = loot of the dead creature. Trade sets are not "kill".
inline bool TrophySetUsable(int a_iDistribution)
{
    return a_iDistribution == 0 || a_iDistribution == 2;
}
// a creature to mark: in the story (enabled) and still alive (a dead one was skinned or will be by now)
inline bool TrophyCreatureShown(bool a_bEnabled, bool a_bDead)
{
    return a_bEnabled && !a_bDead;
}
// 1.13.19: a quest item - kill sources only when nobody has it; a wanted item (find list) - always, all ways to get it
inline bool TrophySearched(bool a_bHeldEmpty, bool a_bWanted)
{
    return a_bHeldEmpty || a_bWanted;
}
inline std::wstring TrophyAction(int a_iDistribution, std::wstring const &a_strCreature, std::wstring const &a_strItem)
{
    if (a_strItem.empty()) // 1.13.20: find list
        return L"убить " + a_strCreature + (a_iDistribution == 2 ? L" (трофей)" : L" (добыча)");
    return L"убить " + a_strCreature + (a_iDistribution == 2 ? L" и снять " : L" и забрать ") + a_strItem;
}

// --- talks that hand out a wanted item (1.13.19) ----------------------------------------------------------------------
// Give(npc|player|item): someone gives the item to the player (Kerth: a pure ore bar after freeing Nordmar)
inline bool NpcGivesItem(char const *a_strFrom, char const *a_strTo, char const *a_strItem, char const *a_strWanted)
{
    auto Eq = [](char const *a, char const *b) {
        if (!a || !b)
            return false;
        for (; *a && *b; ++a, ++b)
            if ((*a | 32) != (*b | 32))
                return false;
        return !*a && !*b;
    };
    return a_strFrom && !Eq(a_strFrom, "player") && Eq(a_strTo, "player") && Eq(a_strItem, a_strWanted);
}
// a one-time talk not yet had; repeatable ones are services/trades (smelting, barter) - not a source to walk to
inline bool TalkSourceShown(bool a_bGiven, bool a_bPermanent)
{
    return !a_bGiven && !a_bPermanent;
}
inline std::wstring TalkSourceAction(std::wstring const &a_strItem, std::wstring const &a_strNpc, bool a_bNow)
{
    return L"получить " + (a_strItem.empty() ? std::wstring() : a_strItem + L" ") + L"у " + a_strNpc +
           (a_bNow ? L"" : L" (разговор пока недоступен)");
}

// 1.13.20: a lying item - in the find list the row's title names it already
inline std::wstring LyingAction(std::wstring const &a_strItem)
{
    return a_strItem.empty() ? std::wstring(L"лежит здесь") : L"найти " + a_strItem;
}
inline bool IsFindKey(std::string const &a_strQuestKey)
{
    return a_strQuestKey.compare(0, 5, "find:") == 0;
}

// --- hidden quests (1.13.0) ---------------------------------------------------------------------------------------
// Ini\QuestMarkers.hidden.txt: one quest key per line, "key<TAB>name for people"; '#' / ';' lines are comments.
// The key is the lower-case quest name (or "give:item:npc"), so a quest added by another mod can be hidden too.
inline std::string HiddenKeyOfLine(std::string a_strLine)
{
    if (a_strLine.compare(0, 3, "\xEF\xBB\xBF") == 0) // UTF-8 BOM (Notepad)
        a_strLine.erase(0, 3);
    size_t b = a_strLine.find_first_not_of(" \t\r\n");
    if (b == std::string::npos || a_strLine[b] == '#' || a_strLine[b] == ';')
        return std::string();
    size_t e = a_strLine.find_first_of(" \t\r\n;#", b);
    std::string k = a_strLine.substr(b, e == std::string::npos ? std::string::npos : e - b);
    for (char &c : k)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + 32);
    return k;
}

// normal view: hidden quests are left out; "show hidden" view: only hidden quests, whatever the layers say
inline bool HiddenViewShown(bool a_bHidden, bool a_bShowHiddenView)
{
    return a_bHidden == a_bShowHiddenView;
}

// legend counters (1.13.3): only entries of the quests the current view can show - the normal view leaves the hidden
// quests out (hidden Hamil_SolveSecret still made "solved, talk after (1)"), the "hidden" view counts only them.
// a_arrTgt: icon of each target entry (others ignored); a_iTargetKind = EAct_Target
inline void LegendCounts(std::vector<int> const &a_arrKind, std::vector<int> const &a_arrTgt,
                         std::vector<bool> const &a_arrHidden, bool a_bShowHiddenView, int *a_pKinds, int a_iKinds,
                         int *a_pTgts, int a_iTgts)
{
    for (int k = 0; k < a_iKinds; ++k)
        a_pKinds[k] = 0;
    for (int t = 0; t < a_iTgts; ++t)
        a_pTgts[t] = 0;
    for (size_t i = 0; i < a_arrKind.size() && i < a_arrTgt.size() && i < a_arrHidden.size(); ++i)
    {
        if (!HiddenViewShown(a_arrHidden[i], a_bShowHiddenView))
            continue;
        int k = a_arrKind[i];
        if (k >= 0 && k < a_iKinds)
            ++a_pKinds[k];
        if (k == EAct_Target && a_arrTgt[i] >= 0 && a_arrTgt[i] < a_iTgts)
            ++a_pTgts[a_arrTgt[i]];
    }
}

// the hide / restore button at the right end of a list line
inline bool InLineButton(int a_iX, int a_iPanelW, int a_iBtnW)
{
    return a_iX >= a_iPanelW - 10 - a_iBtnW && a_iX < a_iPanelW - 4;
}

} // namespace qml

// QuestMarkersLogic.h - engine-free logic of Script_QuestMarkers (standard C++ only), tested by
// tests\QuestMarkersLogicTest.cpp.
#pragma once

#include <algorithm>
#include <cstdarg>
#include <cstdlib>
#include <cwchar>
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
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

// 1.13.29: a quest's DestinationEntity is where to bring someone only for BringNpc / FollowNpc; for the others (Kill:
// "Убей Махмуда" -> Saturas) it is whom to report to afterwards - "потом: вернуться к", yellow, not a target
inline bool DestinationIsBring(int a_iQuestType)
{
    return a_iQuestType == EQT_BringNpc || a_iQuestType == EQT_FollowNpc;
}
// Plunder ("Сундук алхимика": It_Gold -> EusebioChest): the destination is the chest to rob - a target
inline bool DestinationIsPlunder(int a_iQuestType)
{
    return a_iQuestType == EQT_Plunder;
}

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

// 1.13.24: a titled Report target ("найти и поговорить с Хавьер", CNQ FaringAttackPreparation) whose NPC has no talk
// at all the player can have now: the dialog does not open, so it cannot be done yet - grey, only in focus.
// 0 = hidden, 1 = shown, 2 = grey "not yet"
// the dialog opens when the NPC has a talk now, or trades / teaches / can join (the engine adds those options itself:
// Pedar, a trader, has no talk of his own left and still talks)
inline bool DialogOpens(bool a_bAnyTalk, bool a_bTrade, bool a_bTeach, bool a_bParty)
{
    return a_bAnyTalk || a_bTrade || a_bTeach || a_bParty;
}
// 1.13.25: grey text for "already talked" (past, focus only) and "not yet" (future target, shown as usual) entries
inline bool EntryGrey(bool a_bDone, bool a_bLater)
{
    return a_bDone || a_bLater;
}
// which picture: 0 = the entry's own, 1 = grey tick (already talked), 2 = grey hourglass (not yet); a picture added
// after the game started is not loaded until a restart - then the entry's own (the tick fell back to "running")
inline int GreyImage(bool a_bDone, bool a_bLater, bool a_bTickLoaded, bool a_bHourglassLoaded)
{
    if (a_bDone && a_bTickLoaded)
        return 1;
    if (a_bLater && a_bHourglassLoaded)
        return 2;
    return 0;
}
// 1.13.36: a_bTalkLater - the NPC has a talk of THIS quest that is not available yet (Roland, "Штурм Фаринга:
// Подготовка": VangardBarrierNotFree needs all towns free). Then that talk solves the target, not any chat with him:
// grey "потом" (state 3; before, any other talk of Roland's made it a purple target with nothing to say)
inline int ReportTargetState(int a_iQuestType, bool a_bTargetHasTalk, bool a_bHasTitle, bool a_bNpcHasAnyTalk,
                             bool a_bTalkLater = false)
{
    if (a_iQuestType != EQT_Report || a_bTargetHasTalk)
        return 1;
    if (!a_bHasTitle)
        return 0;
    if (a_bTalkLater)
        return 3;
    return a_bNpcHasAnyTalk ? 1 : 2;
}
inline std::wstring LaterTalkAction(std::wstring const &a_strNpc)
{
    return L"потом: поговорить с " + a_strNpc;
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
    return (a_bNow ? std::wstring() : std::wstring(L"потом: ")) + L"получить " +
           (a_strItem.empty() ? std::wstring() : a_strItem + L" ") + L"у " + a_strNpc +
           (a_bNow ? L"" : L" (разговор пока недоступен)");
}
// 1.13.43: a source talk not available yet is grey, like the other "потом" steps (Герман, «Найти: Чистая рудная болванка»)
inline bool TalkSourceLater(bool a_bNow)
{
    return !a_bNow;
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

// 1.13.22: a running quest's talk in which the player hands over an item (Owen takes the long pickaxe, Orrif the ore
// bar and the club) is where to bring it - a target, not just "someone to talk to"
// 1.13.27: a talk with someone who did not give the quest is a step too (Patro joins for Rookward's "След войны"):
// purple "поговорить"; the quest giver stays yellow (report / talk about the quest)
// 1.13.36: the quest giver too (Джордж, "Останки охотника": yellow "в процессе" although there is a talk now) - a talk
// available now is always "поговорить"; yellow stays for "come back later" entries
inline int RunningTalkKind(bool a_bPlayerGivesItem, bool a_bQuestGiver = true)
{
    (void)a_bPlayerGivesItem;
    (void)a_bQuestGiver;
    return EAct_Target;
}
inline std::wstring DeliverAction(std::wstring const &a_strItem, std::wstring const &a_strNpc)
{
    return L"отдать " + a_strItem + L" (" + a_strNpc + L")";
}

// --- sub-quests without a journal name (1.13.23) ---------------------------------------------------------------------
// Brant's "Работа на ферме" (Brant_Report_Workers) has its workers in Brant_BringNpc_Worker_01..03: no journal name,
// their talks write AddQuestLog Brant_Report_Workers. Such a sub-quest is shown inside the quest it writes to.
inline bool UmbrellaShown(bool a_bSubHasTitle, bool a_bUmbrellaRunning)
{
    return !a_bSubHasTitle && a_bUmbrellaRunning;
}
// inside a running quest, "take the sub-quest" is a step of it: a target (talk to the worker), not an offer
inline int UmbrellaKind(int a_iKind)
{
    return a_iKind == EAct_Take ? EAct_Target : a_iKind;
}

// 1.13.28: a turn-in talk of a running quest that is not available yet (Patro's goodbye after "След войны"): nothing
// to say now, come back later. Added after talks and targets, so a live step at the same NPC wins.
inline std::wstring LaterTurnInAction(std::wstring const &a_strNpc)
{
    return L"потом: вернуться к " + a_strNpc;
}

// --- 1.13.30 ---
// an entity without a place (the enclave MoraSul: 0 0 0 - the middle of the map)
inline bool NoPosition(float a_fX, float a_fY, float a_fZ)
{
    return a_fX > -1.0f && a_fX < 1.0f && a_fY > -1.0f && a_fY < 1.0f && a_fZ > -1.0f && a_fZ < 1.0f;
}

// middle value (a town's NPCs: a bounty target far in the desert does not pull the centre away)
inline float Median(std::vector<float> a_arr)
{
    if (a_arr.empty())
        return 0.0f;
    std::sort(a_arr.begin(), a_arr.end());
    return a_arr[a_arr.size() / 2];
}

// map markers closer than this (pixels squared) become one marker with a number: grouping on = an icon, off = a
// third of it (a wolf pack: 4 markers on one spot looked like one)
inline int JoinRadius2(bool a_bGroup, int a_iIcon)
{
    int r = a_bGroup ? a_iIcon : a_iIcon / 3;
    return r * r;
}

// the number on a map marker: more than one quest line there (Kayor: 3 quests, one icon)
inline bool CountShown(int a_iQuests)
{
    return a_iQuests > 1;
}

// world: a kill target that died is not drawn (before the next collection)
inline bool KillGone(bool a_bKillTarget, bool a_bDead)
{
    return a_bKillTarget && a_bDead;
}

// world: collect again soon - an inventory change (picked up / looted a quest item) or a target died; not more
// often than a_uMin ms (a collection takes ~150 ms)
inline bool QuickCollect(bool a_bChanged, unsigned long a_uNow, unsigned long a_uLast, unsigned long a_uMin)
{
    return a_bChanged && a_uNow - a_uLast >= a_uMin;
}

// a running quest's talk that is not available yet and needs items (Senyinda: 5 calendula -> the decoction):
// look for the items
inline bool CondItemsSearched(bool a_bReach, bool a_bGiven, int a_iItems)
{
    return !a_bReach && !a_bGiven && a_iItems > 0;
}

// --- 1.13.31: types for all quests ---
// the type of an entry for the legend's type rows: a target - what to do there; any other entry (offer, running,
// turn-in) - what its quest is about (a kill quest -> "убить")
inline int EntryType(bool a_bTarget, int a_iTgt, int a_iQuestType)
{
    return a_bTarget ? a_iTgt : TargetIcon(a_iQuestType, false);
}

// a type row filters every entry: "only" shows that type alone; otherwise a hidden type is not shown
inline bool TypeShown(int a_iType, unsigned a_uHidden, int a_iOnly)
{
    if (a_iOnly >= 0)
        return a_iType == a_iOnly;
    return a_iType < 0 || a_iType >= ETI_Count || !(a_uHidden & (1u << a_iType));
}

// click on one NPC's marker on the map: 0 = show its quests, 1 = only this target of the focused quest (like a list
// line), 2 = the whole focused quest again (second click)
inline int MapClickAction(bool a_bAllInFocus, bool a_bPinnedThis)
{
    if (!a_bAllInFocus)
        return 0;
    return a_bPinnedThis ? 2 : 1;
}

// --- 1.13.32: "collect" and "hand over" steps of a talk that waits for items (Senyinda: 5 calendula) ---
inline std::wstring CountText(int a_iHave, int a_iNeed)
{
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%d/%d", a_iHave < 0 ? 0 : a_iHave, a_iNeed);
    return buf;
}
// step 1, where the item lies: "собрать Пустынная календула (2/5)"; others (a holder) keep their action + "(2/5)"
inline std::wstring CollectAction(std::wstring const &a_strAction, std::wstring const &a_strItem, int a_iHave,
                                  int a_iNeed)
{
    if (a_strAction == LyingAction(a_strItem))
        return L"собрать " + a_strItem + L" (" + CountText(a_iHave, a_iNeed) + L")";
    return a_strAction + L" (" + CountText(a_iHave, a_iNeed) + L")";
}
// 1.13.33: the item exists as a template (Grok's 40 talks want It_DruidStone_Shadowbeast_03.._40 - no such items)
inline bool ItemKnown(int a_iHave)
{
    return a_iHave >= 0;
}
// enough in the inventory: no more searching
inline bool Collected(int a_iHave, int a_iNeed)
{
    return a_iHave >= a_iNeed && a_iNeed > 0;
}
// 1.13.34: the NPC is already a purple target of the quest ("найти и поговорить с Койлек") but every talk with him
// waits for items - the target becomes the grey hand-over step
inline bool TargetWaitsForItems(bool a_bTarget, bool a_bLater, bool a_bAnyTalkReachable)
{
    return a_bTarget && !a_bLater && !a_bAnyTalkReachable;
}
// step 2 while the talk is not available: grey "потом: отдать Пустынная календула 2/5 (Травница Сенинда)"
inline std::wstring LaterGiveAction(std::wstring const &a_strItems, std::wstring const &a_strNpc)
{
    return L"потом: отдать " + a_strItems + L" (" + a_strNpc + L")";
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
                         int *a_pTgts, int a_iTgts, bool a_bTypesAll = false)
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
        if ((k == EAct_Target || (a_bTypesAll && k >= 0)) && a_arrTgt[i] >= 0 && a_arrTgt[i] < a_iTgts)
            ++a_pTgts[a_arrTgt[i]];
    }
}

// the hide / restore button at the right end of a list line
inline bool InLineButton(int a_iX, int a_iPanelW, int a_iBtnW)
{
    return a_iX >= a_iPanelW - 10 - a_iBtnW && a_iX < a_iPanelW - 4;
}

// --- 1.13.36: "only this layer" (like the type rows) ---
// a click on a layer row's name shows that layer alone (its checkbox ignored); unchecked type rows still apply
inline bool KindShown(int a_iKind, bool a_bLayerOn, int a_iOnly)
{
    if (a_iOnly >= 0)
        return a_iKind == a_iOnly;
    return a_bLayerOn;
}
// the checkbox part of a layer row: icon and ☑ (left of a_iBoxR); the rest = "only this layer"
inline bool LegendBoxHit(int a_iX, int a_iBoxR)
{
    return a_iX < a_iBoxR;
}
// a second click on the same row switches "only" off; another row moves it
inline int ToggleOnly(int a_iOnly, int a_iRow)
{
    return a_iOnly == a_iRow ? -1 : a_iRow;
}

// 1.13.36: kill targets that share a name (Hanson's 11 "Hanson_Deer"): GetEntity finds one - dead after 9 kills -
// the living ones of that name are marked instead, as many as still to kill, at most a_iMax (the nearest)
inline int KillMarks(unsigned a_uAmount, int a_iCounter, int a_iAlive, int a_iMax = 5)
{
    int iLeft = a_uAmount > 0 ? static_cast<int>(a_uAmount) - std::max(0, a_iCounter) : 1;
    return std::max(0, std::min(std::min(iLeft, a_iAlive), a_iMax));
}

// 1.13.37: where a collection spends its time - "quests 40.1 (31%), targets 12.0 (9%)"; parts under a_fMin ms left out
inline std::string LapsText(std::vector<std::pair<std::string, double>> const &a_arrLaps, double a_fTotal,
                            double a_fMin = 1.0)
{
    std::string s;
    char buf[96];
    for (auto const &l : a_arrLaps)
    {
        if (l.second < a_fMin)
            continue;
        int iPct = a_fTotal > 0 ? static_cast<int>(l.second * 100.0 / a_fTotal + 0.5) : 0;
        std::snprintf(buf, sizeof(buf), "%s%s %.1f (%d%%)", s.empty() ? "" : ", ", l.first.c_str(), l.second, iPct);
        s += buf;
    }
    return s;
}

// --- 1.13.38: talk scripts read once per session ---
// The profile (1.13.37) showed 50-70 ms of every collection spent reading the scripts of all ~6000 talks again (who
// gives what). Scripts never change in a session: what matters is kept per talk and read once.
inline bool EqNoCase(char const *a, char const *b)
{
    if (!a || !b)
        return false;
    for (; *a && *b; ++a, ++b)
        if ((*a | 32) != (*b | 32))
            return false;
    return !*a && !*b;
}
inline std::string LowerAscii(char const *a)
{
    std::string s = a ? a : "";
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}
struct SScriptFacts
{
    std::string strPlayerGives;           // first item the player hands over (Give(player|npc|item)), as written
    int iXP = 0;                          // GiveXP sum
    std::vector<std::string> arrNpcGives; // items (lower case) someone gives to the player (Give(npc|player|item))
    std::vector<std::string> arrSetsEvents; // 1.13.48: game events (lower case) the script sets (SetGameEvent)
    std::vector<std::string> arrStartsQuests; // 1.13.50: quests (lower case) the script opens or runs
};
// one script line Command(Entity1|Entity2|ID1)
inline void AddScriptLine(SScriptFacts &a_Facts, char const *a_strCmd, char const *a_strE1, char const *a_strE2,
                          char const *a_strId1)
{
    if (EqNoCase(a_strCmd, "Give"))
    {
        if (a_Facts.strPlayerGives.empty() && PlayerGivesItem(a_strE1, a_strE2, a_strId1))
            a_Facts.strPlayerGives = a_strId1;
        if (a_strId1 && *a_strId1 && NpcGivesItem(a_strE1, a_strE2, a_strId1, a_strId1))
            a_Facts.arrNpcGives.push_back(LowerAscii(a_strId1));
    }
    else if (EqNoCase(a_strCmd, "GiveXP") && a_strId1)
        a_Facts.iXP += std::atoi(a_strId1);
    else if (EqNoCase(a_strCmd, "SetGameEvent") && a_strId1 && *a_strId1)
        a_Facts.arrSetsEvents.push_back(LowerAscii(a_strId1)); // 1.13.48: SetGameEvent(||event)
    else if ((EqNoCase(a_strCmd, "RunQuest") || EqNoCase(a_strCmd, "OpenQuest")) && a_strId1 && *a_strId1)
        a_Facts.arrStartsQuests.push_back(LowerAscii(a_strId1)); // 1.13.50: RunQuest(||quest), OpenQuest(||quest)
}
// 1.13.50: Gebert (Kap Dun) - a daily duel without end: the permanent talk after the win (KapDun_City_Gebert_13, quest
// Gebert_Arena_04) runs Gebert_Report_Arena again; the next day the permanent talk KapDun_City_Gebert_16 (cond Overtime,
// quest Gebert_Report_Arena) opens Gebert_Arena_04 again. Edge = a permanent NPC talk of quest From that opens or runs
// quest To; daily = its cond is Overtime (4). A quest on a cycle of such edges with a daily edge comes back every day
// (Gebert, Brant's provisions, Loreta's food): grey "повторяется", not counted. Not caught: rematch after a lost fight
// (Kingsguard / Vandorn, cond 20, no Overtime), loans (General), town revolutions reopened by World_MCP (not an NPC).
struct SQuestEdge
{
    std::string strFrom; // lower case, quest of the talk
    std::string strTo;   // lower case, quest it starts
    bool bDaily;         // the talk's condition is Overtime
};
inline std::set<std::string> RepeatQuests(std::vector<SQuestEdge> const &a_arrEdges)
{
    std::map<std::string, std::set<std::string>> mapNext;
    for (SQuestEdge const &e : a_arrEdges)
        if (!e.strFrom.empty() && !e.strTo.empty())
            mapNext[e.strFrom].insert(e.strTo);
    auto Reach = [&](std::string const &a_strStart) { // every quest reachable from a_strStart (itself included)
        std::set<std::string> setSeen = {a_strStart};
        std::vector<std::string> arrTodo = {a_strStart};
        while (!arrTodo.empty())
        {
            std::string s = arrTodo.back();
            arrTodo.pop_back();
            auto it = mapNext.find(s);
            if (it != mapNext.end())
                for (std::string const &n : it->second)
                    if (setSeen.insert(n).second)
                        arrTodo.push_back(n);
        }
        return setSeen;
    };
    std::set<std::string> setOut;
    for (SQuestEdge const &e : a_arrEdges)
    {
        if (!e.bDaily || e.strFrom.empty() || e.strTo.empty())
            continue;
        std::set<std::string> setFromTo = Reach(e.strTo); // the daily edge closes a cycle when To leads back to From
        if (!setFromTo.count(e.strFrom))
            continue;
        for (std::string const &q : setFromTo) // on the cycle: reachable from To and leading back to From
            if (Reach(q).count(e.strFrom))
                setOut.insert(q);
        setOut.insert(e.strFrom);
    }
    return setOut;
}
// 1.13.52: the key of the daily cycle an entry belongs to, or "" - by its quest, or by its own sub-quest when the
// entry was moved into an umbrella quest (the move changes strQuestKey before the cycle check)
inline std::string RepeatCycleKey(std::set<std::string> const &a_setRepeat, std::string const &a_strQuestKey,
                                  std::string const &a_strSubQuestKey)
{
    if (a_setRepeat.count(a_strQuestKey))
        return a_strQuestKey;
    if (!a_strSubQuestKey.empty() && a_setRepeat.count(a_strSubQuestKey))
        return a_strSubQuestKey;
    return std::string();
}
inline std::wstring RepeatAction(std::wstring const &a_strAction)
{
    static std::wstring const s_strPrefix = L"повторяется: ";
    if (a_strAction.compare(0, s_strPrefix.size(), s_strPrefix) == 0)
        return a_strAction;
    return s_strPrefix + a_strAction;
}
inline bool FactsGive(SScriptFacts const &a_Facts, std::string const &a_strItemLower)
{
    return std::find(a_Facts.arrNpcGives.begin(), a_Facts.arrNpcGives.end(), a_strItemLower) != a_Facts.arrNpcGives.end();
}
// 1.13.48: "Жрецы ужаса" (Cronos, Bakaresh) - the offer talk CronosAddQuest (Activator) needs CondPlayerKnows=
// CronosWorry, which the ordinary talk CronosWorry sets (SetGameEvent) in the same dialogue, after CronosTellInformation.
// The offer was not available before the talk, so no "можно взять" marker. A talk of the same NPC that is open now
// (or opens through such talks, a few steps deep) and sets every missing fact makes the offer reachable.
struct SLeadTalk
{
    std::string strName;                  // lower case; the talk's name also counts as known once it was had
    std::vector<std::string> arrSets;     // lower case: game events its script sets
    bool bOpenNow = false;                // the player can choose it now
    bool bDone = false;                   // already had and not permanent
    bool bClean = false;                  // nothing but CondPlayerKnows can block it (no items, reputation, ...)
    std::vector<std::string> arrMissing;  // lower case: its CondPlayerKnows the player does not know yet
};
inline bool LeadProvides(SLeadTalk const &a_Talk, std::string const &a_strFact)
{
    return a_Talk.strName == a_strFact ||
           std::find(a_Talk.arrSets.begin(), a_Talk.arrSets.end(), a_strFact) != a_Talk.arrSets.end();
}
// every missing fact is set by a talk that is open now, or that opens by the same rule (a_iDepth more steps)
inline bool FactsObtainable(std::vector<std::string> const &a_arrMissing, std::vector<SLeadTalk> const &a_arrTalks,
                            int a_iDepth = 4)
{
    if (a_arrMissing.empty() || a_iDepth <= 0)
        return false;
    for (std::string const &strFact : a_arrMissing)
    {
        bool bFound = false;
        for (SLeadTalk const &t : a_arrTalks)
        {
            if (t.bDone || !LeadProvides(t, strFact))
                continue;
            if (t.bOpenNow || (t.bClean && FactsObtainable(t.arrMissing, a_arrTalks, a_iDepth - 1)))
            {
                bFound = true;
                break;
            }
        }
        if (!bFound)
            return false;
    }
    return true;
}
// the offer talk itself: not available now only for want of facts those talks set
inline bool ChainOfferShown(bool a_bGiven, bool a_bPermanent, bool a_bClean, bool a_bKnowsNotHit,
                            std::vector<std::string> const &a_arrMissing, std::vector<SLeadTalk> const &a_arrTalks)
{
    return (!a_bGiven || a_bPermanent) && a_bClean && !a_bKnowsNotHit && FactsObtainable(a_arrMissing, a_arrTalks);
}
// 1.13.49: Kan (Ishtar) - SKALVERAM31009 has cond PoliticalFriend (25): IsAvailable passes it, the reputation is
// checked elsewhere (as for parents in Reachable, 1.6.8). Such a talk not had yet is not open, and its facts are not
// obtainable by talking (a_iCond = gEInfoCondType of the lead talk)
inline bool LeadOpenNow(bool a_bReachable, int a_iCond)
{
    return a_bReachable && a_iCond != 24 && a_iCond != 25; // EnclaveFriend, PoliticalFriend
}
// the facts still wanted by these talks (to read only the talks that matter: IsAvailable is not called on all)
inline void AddWantedFacts(std::vector<std::string> const &a_arrMissing, std::vector<std::string> &a_arrWanted)
{
    for (std::string const &s : a_arrMissing)
        if (std::find(a_arrWanted.begin(), a_arrWanted.end(), s) == a_arrWanted.end())
            a_arrWanted.push_back(s);
}

// the kept facts belong to the talk list they were read from: a loaded save builds a new list -> read again
struct SListSig
{
    int iCount;
    void const *pFirst;
    void const *pLast;
};
inline bool SameList(SListSig const &a, SListSig const &b)
{
    return a.iCount == b.iCount && a.pFirst == b.pFirst && a.pLast == b.pLast;
}

// 1.13.39: an NPC simply carries the item (normal stack, Runak's druid stone): "забрать у" promised a talk that does
// not exist. Only if one of his talks hands it out (Give(npc|player|item)) is it "получить ... (разговор)"; otherwise
// it has to be stolen or taken by force. Returns the action and the icon (ETI_Plunder for stealing).
// a_iTalk: 0 no talk gives it, 1 a talk gives it now, 2 a talk gives it but is not open yet (grey "потом")
inline std::wstring CarriedAction(int a_iTalk, std::wstring const &a_strItem, std::wstring const &a_strHolder)
{
    std::wstring strItem = a_strItem.empty() ? std::wstring() : a_strItem + L" ";
    if (a_iTalk == 1)
        return L"получить " + strItem + L"у " + a_strHolder + L" (разговор)";
    if (a_iTalk == 2)
        return L"потом: получить " + strItem + L"у " + a_strHolder + L" (разговор пока недоступен)";
    return L"украсть или отнять " + strItem + L"у " + a_strHolder;
}
inline bool CarriedLater(int a_iTalk)
{
    return a_iTalk == 2;
}
// 1.13.42: a talk that needs the item itself (CondItems) is where the player brings it (Runak NEWM0014), not a hand-out
inline bool TalkNeedsItem(std::vector<std::string> const &a_arrCondLower, std::string const &a_strItemLower)
{
    for (std::string const &s : a_arrCondLower)
        if (s == a_strItemLower)
            return true;
    return false;
}
inline int CarriedIcon(int a_iTalk)
{
    return a_iTalk != 0 ? ETI_Item : ETI_Plunder;
}
// a held item that CarriedAction words: an NPC, normal stack (plunder = defeat, merchandise = buy keep their words)
inline bool CarriedByNpc(bool a_bNpc, int a_iStack)
{
    return a_bNpc && a_iStack == 0;
}

// 1.13.41: the number on a world marker, like on the map: the shown entry and the others of that NPC
inline int WorldCount(int a_iMore)
{
    return 1 + std::max(0, a_iMore);
}

// 1.13.44: click on a group of markers (Roland + Xavier stand together, one quest): 0 = focus its quests, 1 = zoom in.
// Focus when the group has one quest, or the map cannot zoom further; zoom when it is already all in focus.
inline int GroupClickAction(int a_iQuests, bool a_bAllInFocus, bool a_bMaxZoom)
{
    if (a_iQuests <= 0 || a_bAllInFocus)
        return 1;
    return a_iQuests == 1 || a_bMaxZoom ? 0 : 1;
}
inline std::wstring GroupTip(int a_iNpcs, int a_iQuests, int a_iAction)
{
    return L"Здесь " + std::to_wstring(a_iNpcs) + L" NPC, квестов: " + std::to_wstring(a_iQuests) +
           (a_iAction == 0 ? L" (щелчок — только этот квест)" : L" (щелчок — приблизить)");
}

// 1.13.45: the paint stage named in an exception log line ("collect after targets"); null / empty -> "?"
inline std::string StageText(char const *a_strStage, char const *a_strAfter)
{
    std::string s = a_strStage && *a_strStage ? a_strStage : "?";
    if (a_strAfter && *a_strAfter)
        s += std::string(" after ") + a_strAfter;
    return s;
}

// 1.13.46: IsAvailable said yes to Vogred_04 although its CondItems (white deer fur) are not in the inventory - and the
// game did not offer it. A talk is reachable only when every known cond item is there in the needed amount.
// a_arr: (have, need) per cond item; have < 0 = no such item in the game (skipped, see ItemKnown)
inline bool CondItemsMissing(std::vector<std::pair<int, int>> const &a_arr)
{
    for (auto const &p : a_arr)
        if (ItemKnown(p.first) && !Collected(p.first, std::max(1, p.second))) // no Give in the script: 1
            return true;
    return false;
}

// 1.13.47: a talk wants an item that is nowhere (Vogred: white deer fur) and names a secondary NPC (Deer_White) - a
// creature without talks of its own is where the item comes from: kill target. An NPC with talks is not (a witness).
inline bool CondNpcIsSource(int a_iItemEntries, bool a_bNpcHasTalks)
{
    return a_iItemEntries == 0 && !a_bNpcHasTalks;
}
inline std::wstring CondNpcAction(std::wstring const &a_strCreature, std::wstring const &a_strItem)
{
    return L"убить " + a_strCreature + L" и снять " + a_strItem;
}

// --- 1.13.35 (review) ---
// append to a log line without ever overflowing: sprintf_s on overflow calls the invalid parameter handler, which ends
// the game (fastfail, not catchable by __try). Too long = cut. Returns the new length (always < a_uCap).
inline size_t AppendF(char *a_pBuf, size_t a_uCap, size_t a_uLen, char const *a_strFmt, ...)
{
    if (!a_pBuf || a_uCap == 0)
        return 0;
    if (a_uLen >= a_uCap - 1)
    {
        a_pBuf[a_uCap - 1] = 0;
        return a_uCap - 1;
    }
    va_list args;
    va_start(args, a_strFmt);
    int r = std::vsnprintf(a_pBuf + a_uLen, a_uCap - a_uLen, a_strFmt, args);
    va_end(args);
    if (r < 0)
    {
        a_pBuf[a_uLen] = 0;
        return a_uLen;
    }
    return std::min(a_uLen + static_cast<size_t>(r), a_uCap - 1);
}

// IsAvailable kill switch: before 1.13.35 any 20 exceptions in the whole session (positions, names, ...) turned
// IsAvailable off for good - one rare exception every 30 s hid all green/yellow markers after ~10 min. Now only
// IsAvailable's own exceptions count, and only a burst: a_uMax of them within a_uWindow ms.
struct SAvailGate
{
    unsigned long uStart;
    unsigned uCount;
};
// note one IsAvailable exception at a_uNow; true = the burst is reached (stop calling IsAvailable)
unsigned const kAvailMaxBroken = 500; // 1.13.57, see NewTalkList
inline bool AvailGate(SAvailGate &a_Gate, unsigned long a_uNow, unsigned a_uMax = 20, unsigned long a_uWindow = 60000)
{
    if (a_Gate.uCount == 0 || a_uNow - a_Gate.uStart > a_uWindow)
    {
        a_Gate.uStart = a_uNow;
        a_Gate.uCount = 0;
    }
    return ++a_Gate.uCount >= a_uMax;
}

// 1.13.55: infos whose IsAvailable raised an exception (e.g. a talk of an NPC that this modpack does not contain: AV at
// address 0x70) are not asked again. Without it the same 2 broken talks threw on every collection, 20 within a
// minute tripped AvailGate, and the "take" markers of all quests disappeared for the session (22:04 on 19.12.2026).
// The key is the info object's address (cheap: IsAvailable is called thousands of times per collection).
struct SBadInfos
{
    std::set<unsigned long> setAddr;
};
inline bool IsBadInfo(SBadInfos const &a_Bad, unsigned long a_uAddr)
{
    return a_Bad.setAddr.find(a_uAddr) != a_Bad.setAddr.end();
}
// true = newly added (this exception counts toward the burst gate); false = already known
inline bool MarkBadInfo(SBadInfos &a_Bad, unsigned long a_uAddr)
{
    return a_Bad.setAddr.insert(a_uAddr).second;
}
// 1.13.57: the addresses belong to one talk list. A loaded save builds the talks anew, often at reused addresses: a good
// talk at the address of an old broken one was never asked and lost its marker. True = another list: the marks and the
// burst count start again. Each broken talk now counts once per list, so the burst limit (kAvailMaxBroken) can be high:
// with 20, a modpack with 20 broken talks lost all "take" markers at the first collection.
inline bool NewTalkList(SListSig const &a_New, SListSig &a_Known, SBadInfos &a_Bad, SAvailGate &a_Gate)
{
    if (SameList(a_New, a_Known))
        return false;
    a_Known = a_New;
    a_Bad.setAddr.clear();
    a_Gate = {0, 0};
    return true;
}

// 1.13.57: a click = the button went down AND up while the map was open. Opening the map marks the button as "was down"
// (a held button is no click), and the first frame with the button up took that for a click at the old place.
struct SClick
{
    bool bPressSeen = false;
};
inline void MapOpened(SClick &a_Click)
{
    a_Click.bPressSeen = false;
}
inline bool PressBegins(SClick &a_Click, bool a_bDown, bool a_bWasDown)
{
    if (!a_bDown || a_bWasDown)
        return false;
    a_Click.bPressSeen = true;
    return true;
}
inline bool DragAllowed(SClick const &a_Click, bool a_bDown, bool a_bWasDown)
{
    return a_bDown && a_bWasDown && a_Click.bPressSeen;
}
inline bool ClickEnds(SClick const &a_Click, bool a_bDown, bool a_bWasDown, bool a_bDragging)
{
    return !a_bDown && a_bWasDown && !a_bDragging && a_Click.bPressSeen;
}

} // namespace qml

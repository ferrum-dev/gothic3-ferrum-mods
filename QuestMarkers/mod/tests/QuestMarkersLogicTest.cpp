// Offline test of QuestMarkersLogic.h (no SDK). Exit code = number of failed checks.
#include "../QuestMarkersLogic.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>

static int g_iChecks = 0, g_iFails = 0;

static void Check(bool a_b, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_b)
    {
        ++g_iFails;
        std::printf("FAIL: %s\n", a_strWhat);
    }
}

static bool Near(float a, float b)
{
    return std::fabs(a - b) < 1e-5f;
}

int main()
{
    using namespace qml;

    // ViewOnPoint: whole map -> zoomed in on the player
    SView v = ViewOnPoint({1.0f, 0.5f, 0.5f}, 0.2f, 0.7f);
    Check(Near(v.fZoom, kPlayerZoom), "zoom 1 -> player zoom");
    Check(Near(v.fU, 0.2f) && Near(v.fV, 0.7f), "centre moves to the player");

    // already closer: the zoom stays
    v = ViewOnPoint({8.0f, 0.1f, 0.1f}, 0.3f, 0.3f);
    Check(Near(v.fZoom, 8.0f), "closer view keeps its zoom");
    Check(Near(v.fU, 0.3f) && Near(v.fV, 0.3f), "closer view: centre moves");

    // out of range values are clamped
    v = ViewOnPoint({30.0f, 0.5f, 0.5f}, -0.2f, 1.5f);
    Check(Near(v.fZoom, kMaxZoom), "zoom clamped to max");
    Check(Near(v.fU, 0.0f) && Near(v.fV, 1.0f), "centre clamped to the map");

    v = ViewOnPoint({1.0f, 0.5f, 0.5f}, 0.5f, 0.5f, 0.5f);
    Check(Near(v.fZoom, 1.0f), "min zoom below 1 -> stays 1");

    // Clamp
    v = Clamp({0.2f, 0.4f, 0.6f});
    Check(Near(v.fZoom, kMinZoom) && Near(v.fU, 0.4f) && Near(v.fV, 0.6f), "clamp raises zoom only");

    // InRect
    Check(InRect(10, 10, 0, 0, 20, 20), "inside");
    Check(InRect(0, 20, 0, 0, 20, 20), "on the edge");
    Check(!InRect(21, 10, 0, 0, 20, 20), "right of it");
    Check(!InRect(10, -1, 0, 0, 20, 20), "above it");
    Check(!InRect(0, 0, 0, 0, 0, -1), "no rect (bottom < top) -> never");

    // Pressed: edge only
    bool bWas = true;
    Check(!Pressed(true, bWas), "held while opening is not a press");
    Check(!Pressed(false, bWas), "release");
    Check(Pressed(true, bWas), "press");
    Check(!Pressed(true, bWas), "held");
    Check(!Pressed(false, bWas), "release again");

    // FormatDistance
    wchar_t buf[32];
    FormatDistance(3540.0f, buf, 32);
    Check(std::wcscmp(buf, L"35 м") == 0, "35.4 m -> 35 м");
    FormatDistance(-5.0f, buf, 32);
    Check(std::wcscmp(buf, L"0 м") == 0, "negative -> 0 м");
    FormatDistance(99940.0f, buf, 32);
    Check(std::wcscmp(buf, L"999 м") == 0, "999.4 m -> 999 м");
    FormatDistance(123456.0f, buf, 32);
    Check(std::wcscmp(buf, L"1,2 км") == 0, "1234 m -> 1,2 км");
    FormatDistance(1000000.0f, buf, 32);
    Check(std::wcscmp(buf, L"10,0 км") == 0, "10 km");

    // OwnerShown (1.11.1)
    Check(OwnerShown(true, true), "owner: enabled NPC shown");
    Check(!OwnerShown(true, false), "owner: switched-off NPC (NPC_Uve) hidden");
    Check(OwnerShown(false, false), "owner: disabled thing (blessed cup) kept");
    Check(OwnerShown(false, true), "owner: enabled thing shown");

    // WorldShown
    // already talked (1.13.15)
    Check(DoneShown(false, false), "done: ordinary entry not affected");
    Check(!DoneShown(true, false), "done: hidden without focus");
    Check(DoneShown(true, true), "done: shown for the focused quest (furnace helpers)");
    Check(WorldShown(true, true, true, 1e9f, 100.0f, true) && DoneShown(true, true),
          "done: world marker for the focused quest (Thorald)");
    {
        int k[5], t[ETI_Count];
        LegendCounts({EAct_Running, -1}, {0, 0}, {false, false}, false, k, 5, t, ETI_Count);
        Check(k[EAct_Running] == 1, "done: counted as kind -1 = not counted");
    }

    // line focus (1.13.11)
    Check(PinShown(false, false), "pin: no pin - all of the quest");
    Check(PinShown(true, true) && !PinShown(true, false), "pin: only the clicked NPC (Ratgar, not Kert)");
    Check(LineClickAction(false, false) == 0, "line click: new quest - focus + pin");
    Check(LineClickAction(true, false) == 0, "line click: other NPC of the same quest - pin that one");
    Check(LineClickAction(true, true) == 1, "line click: same line again - whole quest");
    Check(LineClickAction(false, true) == 0, "line click: several quests focused - focus this one");

    // focus respects layers (1.13.4)
    Check(FocusShown(true, true, true), "focus+layer: entry on a switched-on layer shown");
    Check(!FocusShown(true, false, true), "focus+layer: yellow talk with layer off hidden (target is on)");
    Check(FocusShown(true, false, false), "focus+layer: nothing of the quest on - whole quest shown");
    Check(!FocusShown(false, true, true), "focus+layer: other quests never");
    Check(!WorldShown(true, true, false, 10.0f, 100.0f, true), "world focus: layer off, quest has a shown entry - hidden");
    Check(WorldShown(true, true, true, 1e9f, 100.0f, true), "world focus: switched-on entry at any distance");
    Check(WorldShown(true, true, false, 1e9f, 100.0f), "focus: any distance, layer off");
    Check(!WorldShown(true, false, true, 10.0f, 100.0f), "focus: other quests hidden");
    Check(WorldShown(false, false, true, 100.0f, 100.0f), "no focus: layer on, on the radius");
    Check(!WorldShown(false, false, true, 101.0f, 100.0f), "no focus: beyond the radius");
    Check(!WorldShown(false, false, false, 1.0f, 100.0f), "no focus: layer off");

    // NeedCollect (GetTickCount wraps round)
    Check(NeedCollect(5, 0, 30000, true, false), "never collected");
    Check(NeedCollect(5, 0, 30000, false, true), "page was open");
    Check(!NeedCollect(29999, 0, 30000, false, false), "before the period");
    Check(NeedCollect(30000, 0, 30000, false, false), "period over");
    Check(NeedCollect(100, 0xFFFFFFFFul - 29900, 30000, false, false), "wrap-round");

    // PinToEdge on a 0..100 x 0..50 screen
    float ox, oy;
    Check(PinToEdge(30, 20, true, 0, 0, 100, 50, ox, oy) && Near(ox, 30) && Near(oy, 20), "on screen stays");
    Check(!PinToEdge(250, 25, true, 0, 0, 100, 50, ox, oy) && Near(ox, 100) && Near(oy, 25), "right -> right edge");
    Check(!PinToEdge(50, -100, true, 0, 0, 100, 50, ox, oy) && Near(ox, 50) && Near(oy, 0), "above -> top edge");
    Check(!PinToEdge(-50, 75, true, 0, 0, 100, 50, ox, oy) && ox >= -1e-3f && ox <= 100 && oy >= 0 && oy <= 50.001f &&
              (Near(ox, 0) || Near(oy, 50)),
          "corner direction -> on the border");
    Check(!PinToEdge(30, 20, false, 0, 0, 100, 50, ox, oy) && oy >= 25 && (Near(ox, 100) || Near(oy, 50)),
          "behind, mirrored left-up -> right/bottom");
    Check(!PinToEdge(50, 25, false, 0, 0, 100, 50, ox, oy) && Near(ox, 50) && Near(oy, 50),
          "straight behind -> bottom middle");
    Check(!PinToEdge(80, 25, false, 0, 0, 100, 50, ox, oy) && Near(ox, 0) && Near(oy, 25), "behind right -> left edge");

    // PlaceFromView: 200 x 100 screen, fx = fy = 1, pinned in 10..190 x 10..90
    Check(PlaceFromView(0, 0, 500, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && Near(ox, 100) && Near(oy, 50),
          "ahead -> centre");
    Check(PlaceFromView(-100, 0, 500, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && Near(ox, 80) && Near(oy, 50),
          "ahead a bit left");
    Check(!PlaceFromView(-500, 0, 100, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && Near(ox, 10) && Near(oy, 50),
          "left, in front -> left edge");
    float ax, ay, bx, by;
    PlaceFromView(-500, 30, 0.5f, 1, 1, 200, 100, 10, 10, 190, 90, ax, ay);
    PlaceFromView(-500, 30, -0.5f, 1, 1, 200, 100, 10, 10, 190, 90, bx, by);
    Check(Near(ax, 10) && Near(bx, 10) && std::fabs(ay - by) < 1.0f, "side of the camera: no jump front/behind");
    Check(!PlaceFromView(-500, 0, -50, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && Near(ox, 10) && oy > 50,
          "behind left -> left edge, lower half");
    Check(!PlaceFromView(0, 0, -500, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && Near(ox, 100) && Near(oy, 90),
          "view: straight behind -> bottom middle");
    Check(!PlaceFromView(300, 0, -500, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && ox > 100 && Near(oy, 90),
          "behind right -> bottom, right half");
    Check(!PlaceFromView(0, 0, 0, 1, 1, 200, 100, 10, 10, 190, 90, ox, oy) && Near(ox, 100) && Near(oy, 90),
          "at the camera -> bottom");
    // turning left past a target on the left: x never jumps to the right edge
    bool bNoJump = true;
    for (int a = -85; a <= 85; a += 5) // target on the left, from left-behind (a < 0) to left-ahead (a > 0)
    {
        float r = a * 3.14159265f / 180;
        float vx = -1000 * std::cos(r), vz = 1000 * std::sin(r);
        PlaceFromView(vx, 150, vz, 1.07f, 1.72f, 1228, 768, 30, 30, 1198, 708, ox, oy);
        if (ox >= 614)
            bNoJump = false;
    }
    Check(bNoJump, "behind on the left stays left");

    // WorldTextShown
    Check(!WorldTextShown(0, true, 100, 100, 100, 100, 50), "never: not even in the centre");
    Check(WorldTextShown(2, true, 0, 0, 100, 100, 50), "always");
    Check(WorldTextShown(1, true, 130, 120, 100, 100, 50), "looked at");
    Check(!WorldTextShown(1, true, 200, 100, 100, 100, 50), "not looked at");
    Check(WorldTextShown(1, false, 0, 0, 100, 100, 50), "pinned to the edge: text");
    Check(!WorldTextShown(0, false, 0, 0, 100, 100, 50), "pinned, never: no text");

    // search
    Check(SearchMatch(L"гиен", L"Охота на гиену. Сэнюем"), "part of a word");
    Check(SearchMatch(L"ГИЕН охот", L"Охота на гиену."), "case, two words in any order");
    Check(!SearchMatch(L"гиен кубок", L"Охота на гиену."), "every word must be there");
    Check(SearchMatch(L"елка", L"Ёлка"), "ё = е");
    Check(SearchMatch(L"masil", L"Огненный кубок Masil"), "latin");
    Check(!SearchMatch(L"   ", L"что угодно"), "only spaces: no match");
    std::wstring q;
    Check(EditQuery(q, L'г', false) && q == L"г", "type");
    Check(!EditQuery(q, 0x08, false) && q == L"г", "control char ignored");
    Check(EditQuery(q, L' ', false) && !EditQuery(q, L' ', false) && q == L"г ", "no double space");
    Check(EditQuery(q, 0, true) && EditQuery(q, 0, true) && !EditQuery(q, 0, true) && q.empty(), "backspace");
    Check(!EditQuery(q, L' ', false), "no leading space");
    std::wstring qq(40, L'а');
    Check(!EditQuery(qq, L'б', false), "max length");

    // ToGui
    Check(Near(ToGui(1280, 1228, 2560), 614), "2560 px -> 1228 GUI");
    Check(Near(ToGui(77, 800, 0), 77), "unknown resolution -> unchanged");

    // TargetIcon (1.12.0)
    Check(TargetIcon(EQT_Kill, false) == ETI_Kill, "icon: kill");
    Check(TargetIcon(EQT_Defeat, false) == ETI_Fight, "icon: defeat");
    Check(TargetIcon(EQT_Arena, false) == ETI_Fight, "icon: arena");
    Check(TargetIcon(EQT_Sparring, false) == ETI_Fight, "icon: sparring");
    Check(TargetIcon(EQT_DriveAway, false) == ETI_Drive, "icon: drive away");
    Check(TargetIcon(EQT_BringNpc, false) == ETI_Escort, "icon: bring, whom");
    Check(TargetIcon(EQT_FollowNpc, false) == ETI_Escort, "icon: follow, whom");
    Check(TargetIcon(EQT_BringNpc, true) == ETI_Place, "icon: bring, destination");
    Check(TargetIcon(EQT_FollowNpc, true) == ETI_Place, "icon: follow, destination");
    Check(TargetIcon(EQT_Kill, true) == ETI_Place, "icon: any destination is a place");
    Check(TargetIcon(EQT_EnterArea, false) == ETI_Place, "icon: enter area");
    Check(TargetIcon(EQT_Report, false) == ETI_Talk, "icon: report");
    Check(TargetIcon(EQT_HasItems, false) == ETI_Item, "icon: items");
    Check(TargetIcon(EQT_Plunder, false) == ETI_Plunder, "icon: plunder");
    Check(TargetIcon(EQT_FreeEnclave, false) == ETI_Free, "icon: free enclave");
    Check(TargetIcon(EQT_SpellCast, false) == ETI_Spell, "icon: spell");
    Check(TargetIcon(9, false) == ETI_Generic, "icon: unused type 9");
    Check(TargetIcon(99, false) == ETI_Generic, "icon: unknown type (other mods)");
    Check(TargetIcon(-1, false) == ETI_Generic, "icon: negative");

    // report targets need a talk (1.13.1)
    Check(!ReportTargetShown(EQT_Report, false, false), "report: hidden quest, no talk at the target - hidden");
    Check(ReportTargetShown(EQT_Report, true, false), "report: hidden quest, target has a talk - shown");
    Check(ReportTargetShown(EQT_Report, false, true), "report: journal quest without own talk - shown (any talk)");
    Check(ReportTargetShown(EQT_Kill, false, false), "report rule: kill targets need no talk");
    Check(ReportTargetShown(EQT_BringNpc, false, false), "report rule: escort targets need no talk");

    // talks after a solved quest (1.12.2)
    Check(!AfterQuestTalkShown(4), "after quest: parent menu node hidden");
    Check(!OfferShown(4, false), "offer: menu without a talk of the quest (Larson smelting) hidden");
    Check(OfferShown(4, true), "offer: menu with a talk of the quest under it (Kirk) shown");
    Check(OfferShown(3, false) && OfferShown(2, false), "offer: ordinary talks shown");
    Check(GeneralOfferShown(false, false, false, true), "general offer: quest without offer talk (Hanson deer) shown");
    Check(!GeneralOfferShown(true, false, false, true), "general offer: quest with own offer talk - that one is used");
    Check(!GeneralOfferShown(false, true, false, true), "general offer: talk already chosen");
    Check(GeneralOfferShown(false, true, true, true), "general offer: permanent talk stays");
    Check(!GeneralOfferShown(false, false, false, false), "general offer: unreachable talk");
    Check(AfterQuestTalkShown(3), "after quest: info (reward) shown");
    Check(AfterQuestTalkShown(1), "after quest: important shown");
    Check(AfterQuestTalkShown(7), "after quest: running/push shown");

    // target groups (1.12.1)
    Check(ParseTargetMask("kill") == (1u << ETI_Kill), "mask: one");
    Check(ParseTargetMask(" Kill, ITEM ;spell") == ((1u << ETI_Kill) | (1u << ETI_Item) | (1u << ETI_Spell)),
          "mask: case, spaces, separators");
    Check(ParseTargetMask("") == 0, "mask: empty");
    Check(ParseTargetMask("dragons,kill") == (1u << ETI_Kill), "mask: unknown word skipped");
    Check(ParseTargetMask("other") == 1u, "mask: other = bit 0");
    Check(ParseTargetMask(nullptr) == 0, "mask: null");
    Check(FormatTargetMask(0) == "", "format: none");
    Check(FormatTargetMask((1u << ETI_Kill) | (1u << ETI_Item)) == "kill,item", "format: two");
    {
        bool bRound = true;
        for (unsigned m = 0; m < (1u << ETI_Count); m += 37)
            bRound = bRound && ParseTargetMask(FormatTargetMask(m).c_str()) == m;
        Check(bRound, "mask: format -> parse round trip");
    }
    Check(TargetGroupShown(false, ETI_Generic, 0xFFFF, -1), "group: non-target always (hidden bits)");
    Check(!TargetGroupShown(false, ETI_Generic, 0, ETI_Kill), "group: only-mode hides non-targets");
    Check(TargetGroupShown(true, ETI_Kill, 0, ETI_Kill), "group: only kill shows kill");
    Check(!TargetGroupShown(true, ETI_Item, 0, ETI_Kill), "group: only kill hides item");
    Check(TargetGroupShown(true, ETI_Kill, 1u << ETI_Kill, ETI_Kill), "group: only ignores hidden");
    Check(!TargetGroupShown(true, ETI_Kill, 1u << ETI_Kill, -1), "group: hidden kill");
    Check(TargetGroupShown(true, ETI_Item, 1u << ETI_Kill, -1), "group: item not hidden");
    Check(!TargetGroupShown(true, ETI_Generic, 1u, -1), "group: other hidden");
    Check(TargetGroupShown(true, 99, 0xFFFFFFFFu, -1), "group: bad icon index never hidden");

    // legend rows with target icons (1.12.0): 5 layers + group + world = 7 items
    Check(LegendRowOf(EAct_Target, 2) == EAct_Target, "legend: targets line stays");
    Check(LegendRowOf(EAct_Ready, 2) == 0, "legend: ready first");
    Check(LegendRowOf(EAct_Take, 2) == EAct_Take + 2, "legend: take after the icon rows");
    Check(LegendRowOf(6, 3) == 9, "legend: world after 3 icon rows");
    Check(LegendRowOf(EAct_Take, 0) == EAct_Take, "legend: no icons, no shift");
    Check(LegendItemAt(EAct_Target, 2, 7) == EAct_Target, "legend hit: targets");
    Check(LegendItemAt(EAct_Target + 1, 2, 7) == -1, "legend hit: icon row 1");
    Check(LegendItemAt(EAct_Target + 2, 2, 7) == -1, "legend hit: icon row 2");
    Check(LegendItemAt(EAct_Target + 3, 2, 7) == EAct_Take, "legend hit: take");
    Check(LegendItemAt(8, 2, 7) == 6, "legend hit: world, last row");
    Check(LegendItemAt(9, 2, 7) == -1, "legend hit: below");
    Check(LegendItemAt(-1, 2, 7) == -1, "legend hit: above");
    Check(LegendItemAt(4, 0, 7) == EAct_Take, "legend hit: no icon rows");
    {
        bool bRound = true;
        for (int r = 0; r < 4; ++r)
            for (int it = 0; it < 7; ++it)
                bRound = bRound && LegendItemAt(LegendRowOf(it, r), r, 7) == it;
        Check(bRound, "legend: row of an item hits the item");
    }
    {
        std::vector<int> x, row;
        Check(FlowRows({100, 100, 100}, 250, 10, x, row) == 2, "flow: 2 rows");
        Check(x[0] == 0 && x[1] == 110 && row[1] == 0 && x[2] == 0 && row[2] == 1, "flow: positions");
        Check(FlowRows({}, 250, 10, x, row) == 0, "flow: empty");
        Check(FlowRows({400}, 250, 10, x, row) == 1 && x[0] == 0, "flow: too wide alone still one row");
        Check(FlowRows({100, 140}, 250, 10, x, row) == 1 && x[1] == 110, "flow: exact fit");
        Check(FlowRows({100, 141}, 250, 10, x, row) == 2, "flow: one pixel too many");
    }

    // ActionText
    Check(ActionText(EAct_Target, EQT_Kill, false, L"Кнут") == L"убить Кнут", "kill");
    Check(ActionText(EAct_Target, EQT_Defeat, false, L"Кнут") == L"победить Кнут", "defeat");
    Check(ActionText(EAct_Target, EQT_Report, false, L"Синикар") == L"найти и поговорить с Синикар", "report");
    Check(ActionText(EAct_Target, EQT_BringNpc, false, L"Мурак") == L"привести Мурак", "bring: whom");
    Check(ActionText(EAct_Target, EQT_BringNpc, true, L"Синикар") == L"привести к Синикар", "bring: to whom");
    Check(ActionText(EAct_Target, EQT_FollowNpc, true, L"Ворота") == L"дойти до Ворота", "follow: destination");
    Check(ActionText(EAct_Target, 99, false, L"X") == L"цель: X", "unknown type");
    Check(ActionText(EAct_Running, EQT_Kill, false, L"Кнут") == L"поговорить с Кнут", "running: talk, type ignored");
    Check(ActionText(EAct_Ready, EQT_Kill, false, L"Кнут") == L"сдать квест: Кнут", "ready");
    Check(ActionText(EAct_Take, EQT_Kill, false, L"Кнут") == L"взять квест у Кнут", "take");
    Check(ActionText(EAct_Blocked, EQT_Kill, false, L"Кнут") == L"за наградой / продолжением к Кнут", "blocked");

    // ItemId: same item -> same id, other place -> other id
    Check(ItemId("it_bread", 12345.0f, -6789.0f) == "it_bread#123_-67", "item id");
    Check(ItemId("it_bread", 12390.0f, -6750.0f) == ItemId("it_bread", 12345.0f, -6789.0f), "same metre -> same id");
    Check(ItemId("it_bread", 12500.0f, -6789.0f) != ItemId("it_bread", 12345.0f, -6789.0f), "other place");

    // Nearest
    std::vector<int> n = Nearest({50.0f, 10.0f, 30.0f, 10.0f}, 3);
    Check(n.size() == 3 && n[0] == 1 && n[1] == 3 && n[2] == 2, "nearest 3, ties keep order");
    Check(Nearest({1.0f, 2.0f}, 5).size() == 2, "fewer than max");
    Check(Nearest({1.0f}, 0).empty() && Nearest({}, 3).empty(), "none");
    n = Nearest({3.0f, 1.0f, 2.0f}, 3);
    Check(n.size() == 3 && n[0] == 1 && n[1] == 2 && n[2] == 0, "exactly max: all, sorted");
    Check(Nearest({1.0f, 2.0f}, -1).empty(), "negative max -> none");

    // find file
    Check(IsRecipeTemplate("It_Recipe_Breastplate"), "recipe");
    Check(IsRecipeTemplate("IT_RECIPE_X"), "recipe case");
    Check(!IsRecipeTemplate("It_Breastplate"), "not recipe");
    Check(!IsRecipeTemplate("It_Rec"), "short");
    Check(ParseFindLine("It_Breastplate") == "It_Breastplate", "find plain");
    Check(ParseFindLine("\xEF\xBB\xBFIt_Breastplate\r") == "It_Breastplate", "find BOM, CR");
    Check(ParseFindLine("  It_Breastplate   # нагрудник") == "It_Breastplate", "find comment after");
    Check(ParseFindLine("# comment").empty(), "find comment");
    Check(ParseFindLine("   ").empty(), "find blank");
    Check(ParseFindLine("two words").empty(), "find spaces");

    // giving talks
    Check(GiveAction(L"Освященный кубок Огня") == L"отдать Освященный кубок Огня", "give action");
    Check(GiveKey("it_cup", "roland") != GiveKey("it_cup", "wenzel"), "give key per NPC");
    Check(GiveKey("it_cup", "roland") == "give:it_cup:roland", "give key");
    Check(GiveTalkShown(false), "give talk: one-time (blessed cup) listed");
    Check(!GiveTalkShown(true), "give talk: repeatable (Runak's golem heart) = trade, hidden");
    Check(PlayerGivesItem("player", "npc", "It_FiremageCup_Blessed"), "player gives a cup");
    Check(PlayerGivesItem("Player", "NPC", "it_x"), "case");
    Check(!PlayerGivesItem("npc", "player", "It_FiremageCup"), "npc gives: no");
    Check(!PlayerGivesItem("player", "npc", "It_Gold"), "gold: no");
    Check(!PlayerGivesItem("player", "npc", ""), "no item");
    Check(!PlayerGivesItem(nullptr, "npc", "It_X"), "null");

    // ThingAction
    Check(ThingAction(EAct_Running, L"Священный огонь") == L"использовать: Священный огонь", "thing, running");
    Check(ThingAction(EAct_Ready, L"Священный огонь") == L"сдать квест: Священный огонь", "thing, ready");

    // HolderAction
    Check(HolderAction(true, 0, L"Кубок", L"Масил") == L"забрать Кубок у Масил", "item at an NPC");
    Check(HolderAction(false, 0, L"Кубок", L"Сундук") == L"найти Кубок (Сундук)", "item in a chest");
    Check(HolderAction(true, 2, L"Шкура гиены", L"Сэнюем") == L"купить Шкура гиены у Сэнюем", "trader");
    Check(HolderAction(true, 1, L"Шкура гиены", L"Гиена") == L"победить Гиена и забрать Шкура гиены", "plunder");
    Check(HolderAction(false, 1, L"Кубок", L"Сундук") == L"найти Кубок (Сундук)", "chest treasure = chest");


    // legend counters without hidden quests (1.13.3)
    {
        int k[5], t[ETI_Count];
        std::vector<int> arrK = {EAct_Blocked, EAct_Ready, EAct_Target, EAct_Target, EAct_Target};
        std::vector<int> arrT = {0, 0, ETI_Kill, ETI_Kill, ETI_Item};
        std::vector<bool> arrH = {true, false, false, true, false};
        LegendCounts(arrK, arrT, arrH, false, k, 5, t, ETI_Count);
        Check(k[EAct_Blocked] == 0, "counts: hidden quest's blocked talk not counted");
        Check(k[EAct_Ready] == 1 && k[EAct_Target] == 2, "counts: visible ones counted");
        Check(t[ETI_Kill] == 1 && t[ETI_Item] == 1, "counts: target icons without hidden");
        LegendCounts(arrK, arrT, arrH, true, k, 5, t, ETI_Count);
        Check(k[EAct_Blocked] == 1 && k[EAct_Target] == 1 && k[EAct_Ready] == 0, "counts: hidden view counts hidden only");
        Check(t[ETI_Kill] == 1 && t[ETI_Item] == 0, "counts: hidden view icons");
        LegendCounts({}, {}, {}, false, k, 5, t, ETI_Count);
        Check(k[0] == 0 && t[0] == 0, "counts: empty resets");
        LegendCounts({9, -1}, {0, 0}, {false, false}, false, k, 5, t, ETI_Count);
        Check(k[0] == 0 && k[4] == 0, "counts: bad kinds ignored");
    }

    // hidden quests (1.13.0)
    Check(HiddenKeyOfLine("Nomads_Bakaresh\tNomads of Bakaresh") == "nomads_bakaresh", "hidden: key before tab, lower case");
    Check(HiddenKeyOfLine("\xEF\xBB\xBFOrc_Quest") == "orc_quest", "hidden: BOM skipped");
    Check(HiddenKeyOfLine("  give:it_ore:npc_x  ; note") == "give:it_ore:npc_x", "hidden: give key, spaces, comment");
    Check(HiddenKeyOfLine("# comment").empty(), "hidden: # line");
    Check(HiddenKeyOfLine("; comment").empty(), "hidden: ; line");
    Check(HiddenKeyOfLine("   \r").empty(), "hidden: blank line");
    Check(HiddenKeyOfLine("Quest\r") == "quest", "hidden: CRLF");
    Check(HiddenViewShown(false, false), "hidden: normal quest in normal view");
    Check(!HiddenViewShown(true, false), "hidden: hidden quest not in normal view");
    Check(HiddenViewShown(true, true), "hidden: hidden quest in hidden view");
    Check(!HiddenViewShown(false, true), "hidden: normal quest not in hidden view");
    Check(InLineButton(380, 400, 24), "hidden: button hit");
    Check(!InLineButton(300, 400, 24), "hidden: text is not the button");
    Check(!InLineButton(398, 400, 24), "hidden: past the panel edge");
    Check(LegendItemAt(EAct_Take + 2 + 3, 2, 8) == 7, "legend hit: hidden row after world");
    Check(LegendRowOf(7, 2) == 9, "legend: hidden row after 2 icon rows");
    // 2026-12-12: gaps found by mutation testing (a changed operator in QuestMarkersLogic.h passed all checks)
    Check(InRect(5, 10, 0, 0, 10, 10), "mut: InRect bottom edge inside");
    Check(InRect(10, 5, 0, 0, 10, 10), "mut: InRect right edge inside");
    Check(!InRect(11, 5, 0, 0, 10, 10), "mut: InRect right of the edge outside");
    {
        float px = 0, py = 0;
        Check(PinToEdge(100, 25, true, 0, 0, 100, 50, px, py) && Near(px, 100), "mut: PinToEdge right edge on screen");
    }
    {
        wchar_t buf[32];
        FormatDistance(100000.0f, buf, 32);
        Check(std::wcscmp(buf, L"1,0 км") == 0, "mut: exactly 1000 m -> km");
        FormatDistance(99940.0f, buf, 32);
        Check(std::wcscmp(buf, L"999 м") == 0, "mut: 999.4 m stays metres");
    }
    {
        float px = 0, py = 0;
        Check(PinToEdge(50, 50, true, 0, 0, 100, 50, px, py) && Near(px, 50) && Near(py, 50),
              "mut: PinToEdge point on the bottom edge is on screen");
        Check(PlaceFromView(0, 100, 500, 1, 1, 200, 100, 10, 10, 190, 90, px, py) && Near(px, 100) && Near(py, 40),
              "mut: PlaceFromView above the centre -> higher on screen");
        Check(PlaceFromView(0, -100, 500, 1, 1, 200, 100, 10, 10, 190, 90, px, py) && Near(py, 60),
              "mut: PlaceFromView below the centre -> lower on screen");
        Check(!PlaceFromView(0, 0, 1.0f, 1, 1, 200, 100, 10, 10, 190, 90, px, py),
              "mut: PlaceFromView at the near plane (1 cm) is not projected");
    }
    Check(SearchFold(L'Z') == L'z', "mut: SearchFold Z");
    Check(SearchFold(static_cast<wchar_t>(0x042F)) == static_cast<wchar_t>(0x044F), "mut: SearchFold Я");
    Check(SearchFold(L'[') == L'[', "mut: SearchFold [ after Z unchanged");
    Check(TargetGroupShown(true, ETI_Generic, 0, ETI_Generic), "mut: only group 'other' (0) shows it");
    Check(!TargetGroupShown(true, ETI_Kill, 0, ETI_Generic), "mut: only group 'other' (0) hides kill");
    Check(TargetGroupShown(true, ETI_Count, 0xFFFFFFFFu, -1), "mut: icon index = ETI_Count never hidden");
    Check(FormatTargetMask(0xFFFFFFFFu) == "other,kill,fight,drive,escort,place,talk,item,plunder,free,spell",
          "mut: FormatTargetMask ignores bits past the last group");
    Check(!PlayerGivesItem("playerx", "npc", "it_cup"), "mut: 'playerx' is not the player");
    Check(PlayerGivesItem("player", "playerx", "it_cup"), "mut: to 'playerx' is not to the player");
    Check(PlayerGivesItem("player", "npc", "it_gold_ring"), "mut: it_gold_ring is not gold");
    Check(!PlayerGivesItem("play", "npc", "it_cup"), "mut: 'play' is not the player");
    Check(HiddenKeyOfLine("QUESTZ") == "questz", "mut: HiddenKeyOfLine Z");
    Check(InLineButton(366, 400, 24), "mut: InLineButton left edge");
    Check(!InLineButton(365, 400, 24), "mut: InLineButton left of the edge");
    // trophies (1.13.18)
    Check(TrophySetUsable(2), "trophy: Trophy set (skinning) is a kill source");
    Check(TrophySetUsable(0), "trophy: Plunder set (loot) is a kill source");
    Check(!TrophySetUsable(4) && !TrophySetUsable(5), "trophy: trade sets are not a kill source");
    Check(!TrophySetUsable(1) && !TrophySetUsable(6) && !TrophySetUsable(-1), "mut: unique/mining/unknown not usable");
    Check(TrophyCreatureShown(true, false), "trophy: live creature in the story is marked");
    Check(!TrophyCreatureShown(true, true), "trophy: dead creature is not marked");
    Check(!TrophyCreatureShown(false, false), "trophy: disabled creature is not marked");
    Check(TrophyAction(2, L"Снежный тролль", L"Кость") == L"убить Снежный тролль и снять Кость", "trophy: action skin");
    Check(TrophyAction(0, L"Волк", L"Ключ") == L"убить Волк и забрать Ключ", "trophy: action loot");
    Check(TrophySearched(true, false), "trophy: quest item nobody has -> kill sources");
    Check(!TrophySearched(false, false), "trophy: quest item someone has -> no kill sources");
    Check(TrophySearched(false, true), "trophy: wanted item someone has -> kill sources too");
    Check(TrophySearched(true, true), "mut: wanted item nobody has -> kill sources");
    // talk sources (1.13.19)
    Check(NpcGivesItem("npc", "player", "It_Sword_PureOre", "it_sword_pureore"), "talksrc: npc gives to player");
    Check(!NpcGivesItem("player", "npc", "It_Sword_PureOre", "it_sword_pureore"), "talksrc: player gives - not a source");
    Check(!NpcGivesItem("npc", "player", "It_Sword_RawOre", "it_sword_pureore"), "talksrc: other item");
    Check(!NpcGivesItem("npc", "npc2", "It_Sword_PureOre", "it_sword_pureore"), "talksrc: to someone else");
    Check(!NpcGivesItem(nullptr, "player", "It_X", "it_x"), "mut: null giver");
    Check(NpcGivesItem("", "player", "It_X", "it_x"), "talksrc: empty giver = the talk's NPC");
    Check(!NpcGivesItem("npc", "player", "It_Sword_PureOreX", "it_sword_pureore"), "mut: longer item name");
    Check(TalkSourceShown(false, false), "talksrc: one-time talk not had -> shown");
    Check(!TalkSourceShown(true, false), "talksrc: had -> hidden");
    Check(!TalkSourceShown(false, true), "talksrc: repeatable service -> hidden");
    Check(TalkSourceAction(L"Б", L"Керт", true) == L"получить Б у Керт", "talksrc: action now");
    Check(TalkSourceAction(L"Б", L"Керт", false) == L"потом: получить Б у Керт (разговор пока недоступен)", "talksrc: later");
    Check(TalkSourceLater(false) && !TalkSourceLater(true), "talksrc: grey when later");
    // find list short actions (1.13.20)
    Check(HolderAction(false, 0, L"", L"Королевский сундук") == L"лежит: Королевский сундук", "find: chest short");
    Check(HolderAction(true, 2, L"", L"Ингвар") == L"купить у Ингвар", "find: buy short");
    Check(HolderAction(true, 0, L"", L"Хасан") == L"забрать у Хасан", "find: npc short");
    Check(HolderAction(true, 1, L"", L"Хасан") == L"победить Хасан и забрать", "find: plunder short");
    Check(HolderAction(true, 2, L"Б", L"Ингвар") == L"купить Б у Ингвар", "mut: quest action keeps the item");
    Check(TrophyAction(2, L"Тролль", L"") == L"убить Тролль (трофей)", "find: trophy short");
    Check(TrophyAction(0, L"Орк", L"") == L"убить Орк (добыча)", "find: loot short");
    Check(TalkSourceAction(L"", L"Керт", false) == L"потом: получить у Керт (разговор пока недоступен)", "find: talk short");
    Check(TalkSourceAction(L"", L"Керт", true) == L"получить у Керт", "find: talk short now");
    Check(LyingAction(L"") == L"лежит здесь" && LyingAction(L"Б") == L"найти Б", "find: lying");
    Check(IsFindKey("find:it_x") && !IsFindKey("fin") && !IsFindKey("pedarhornrocktroll"), "find: key");
    // delivery talks (1.13.22)
    Check(RunningTalkKind(true) == EAct_Target, "deliver: hand-over talk is a target");
    Check(RunningTalkKind(false) == EAct_Target, "deliver: plain talk is a talk target too (1.13.36)");
    Check(DeliverAction(L"Кирка", L"Оуэн") == L"отдать Кирка (Оуэн)", "deliver: action");
    // umbrella quests (1.13.23)
    Check(UmbrellaShown(false, true), "umbrella: nameless sub-quest of a running quest -> inside it");
    Check(!UmbrellaShown(true, true), "umbrella: sub-quest with its own name stays itself");
    Check(!UmbrellaShown(false, false), "umbrella: parent not running -> stays itself");
    Check(UmbrellaKind(EAct_Take) == EAct_Target, "umbrella: offer becomes a target");
    Check(UmbrellaKind(EAct_Ready) == EAct_Ready && UmbrellaKind(EAct_Running) == EAct_Running &&
              UmbrellaKind(EAct_Target) == EAct_Target,
          "umbrella: other kinds unchanged");
    // report target state (1.13.24)
    Check(ReportTargetState(EQT_Report, false, true, false) == 2, "report: titled, NPC has no talk now -> grey");
    Check(ReportTargetState(EQT_Report, false, true, true) == 1, "report: titled, NPC has some talk -> shown");
    Check(ReportTargetState(EQT_Report, true, true, false) == 1, "report: NPC has a talk of the quest -> shown");
    Check(ReportTargetState(EQT_Report, false, false, true) == 0, "report: untitled without quest talk -> hidden");
    Check(ReportTargetState(EQT_Report + 1, false, false, false) == 1, "report: other quest types always shown");
    Check(ReportTargetState(EQT_Report, false, true, true, true) == 3, "report: own talk later beats any chat (Roland)");
    Check(ReportTargetState(EQT_Report, true, true, true, true) == 1, "report: own talk now -> shown");
    Check(ReportTargetState(EQT_Report, false, false, true, true) == 0, "report: untitled stays hidden");
    Check(ReportTargetState(EQT_Report + 1, false, true, true, true) == 1, "report: other types ignore later");
    Check(LaterTalkAction(L"Роланд") == L"потом: поговорить с Роланд", "later talk text");
    Check(DialogOpens(false, true, false, false), "dialog: trader without talks still talks");
    Check(DialogOpens(false, false, true, false) && DialogOpens(false, false, false, true), "dialog: teacher / party");
    Check(DialogOpens(true, false, false, false), "dialog: has a talk");
    Check(!DialogOpens(false, false, false, false), "dialog: nothing -> does not open");
    Check(EntryGrey(false, true) && EntryGrey(true, false) && !EntryGrey(false, false), "later: grey text");
    Check(DoneShown(false, false), "later: a not-yet target (bDone false) is shown without focus");
    Check(GreyImage(false, true, true, true) == 2, "later: hourglass");
    Check(GreyImage(false, true, true, false) == 0, "later: hourglass not loaded yet -> own icon");
    Check(GreyImage(true, false, true, true) == 1, "done: tick");
    Check(GreyImage(false, false, true, true) == 0, "plain entry: own icon");
    // running talk with a non-giver (1.13.27)
    Check(RunningTalkKind(false, false) == EAct_Target, "talkstep: someone else (Patro) -> target");
    Check(RunningTalkKind(false, true) == EAct_Target, "talkstep: quest giver -> talk target (1.13.36, Джордж)");
    Check(RunningTalkKind(true, true) == EAct_Target, "talkstep: hand-over to the giver -> target");
    Check(LaterTurnInAction(L"Умелец Патро") == L"потом: вернуться к Умелец Патро", "later turn-in: action");
    // destination meaning (1.13.29)
    Check(DestinationIsBring(EQT_BringNpc) && DestinationIsBring(EQT_FollowNpc), "dest: escort quests bring");
    Check(!DestinationIsBring(EQT_Kill), "dest: kill quest -> report to (Saturas)");
    Check(!DestinationIsBring(EQT_HasItems) && !DestinationIsBring(EQT_Report) && !DestinationIsBring(EQT_Defeat),
          "dest: other types report to");
    Check(DestinationIsPlunder(EQT_Plunder) && !DestinationIsBring(EQT_Plunder), "dest: plunder -> the chest to rob");
    Check(!DestinationIsPlunder(EQT_Kill) && !DestinationIsPlunder(EQT_BringNpc), "dest: not plunder");
    // 1.13.30
    Check(NoPosition(0, 0, 0) && NoPosition(0.5f, -0.5f, 0), "nopos: origin");
    Check(!NoPosition(90581, 5277, -9566) && !NoPosition(0, 0, 5), "nopos: a real place");
    Check(Median({1, 100, 2}) == 2 && Median({}) == 0 && Median({5}) == 5, "median");
    Check(JoinRadius2(true, 30) == 900 && JoinRadius2(false, 30) == 100, "join radius");
    Check(CountShown(3) && !CountShown(1), "count on marker");
    Check(KillGone(true, true) && !KillGone(true, false) && !KillGone(false, true), "kill gone");
    Check(QuickCollect(true, 10000, 7000, 2000) && !QuickCollect(true, 10000, 9000, 2000) &&
              !QuickCollect(false, 10000, 0, 2000), "quick collect");
    Check(CondItemsSearched(false, false, 1) && !CondItemsSearched(true, false, 1) &&
              !CondItemsSearched(false, true, 1) && !CondItemsSearched(false, false, 0), "cond items searched");
    // 1.13.31
    Check(EntryType(true, ETI_Item, EQT_Kill) == ETI_Item, "type: a target keeps its icon");
    Check(EntryType(false, ETI_Generic, EQT_Kill) == ETI_Kill, "type: running kill quest -> kill");
    Check(EntryType(false, ETI_Generic, EQT_Report) == ETI_Talk, "type: report quest -> talk");
    Check(TypeShown(ETI_Kill, 0, ETI_Kill) && !TypeShown(ETI_Talk, 0, ETI_Kill), "type only");
    Check(!TypeShown(ETI_Kill, 1u << ETI_Kill, -1) && TypeShown(ETI_Talk, 1u << ETI_Kill, -1), "type hidden");
    Check(!TypeShown(ETI_Count - 1, 1u << (ETI_Count - 1), -1), "type hidden: last row");
    Check(TypeShown(ETI_Count, 0xFFFFFFFFu, -1) && TypeShown(-1, 0xFFFFFFFFu, -1),
          "type outside the rows (other mods' types) is always shown");
    Check(MapClickAction(false, false) == 0 && MapClickAction(true, false) == 1 && MapClickAction(true, true) == 2,
          "map click: focus / pin / whole quest");
    {
        int k[5], t[ETI_Count];
        LegendCounts({EAct_Running, EAct_Target, -1}, {ETI_Kill, ETI_Kill, ETI_Kill}, {false, false, false}, false, k,
                     5, t, ETI_Count, true);
        Check(t[ETI_Kill] == 2, "legend counts: types of all kinds, not grey");
        LegendCounts({EAct_Running, EAct_Target}, {ETI_Kill, ETI_Kill}, {false, false}, false, k, 5, t, ETI_Count);
        Check(t[ETI_Kill] == 1, "legend counts: old - targets only");
    }
    // 1.13.32
    Check(CountText(2, 5) == L"2/5" && CountText(-1, 5) == L"0/5", "count text");
    Check(CollectAction(LyingAction(L"Календула"), L"Календула", 2, 5) == L"собрать Календула (2/5)",
          "collect: lying item");
    Check(CollectAction(L"купить у Торговец", L"Календула", 0, 5) == L"купить у Торговец (0/5)", "collect: holder");
    Check(Collected(5, 5) && Collected(6, 5) && !Collected(4, 5) && !Collected(0, 0), "collected");
    Check(LaterGiveAction(L"Календула 2/5", L"Сенинда") == L"потом: отдать Календула 2/5 (Сенинда)", "later give");
    Check(ItemKnown(0) && ItemKnown(3) && !ItemKnown(-1), "item known (1.13.33)");
    Check(TargetWaitsForItems(true, false, false) && !TargetWaitsForItems(true, false, true) &&
              !TargetWaitsForItems(false, false, false) && !TargetWaitsForItems(true, true, false),
          "target waits for items (1.13.34)");

    // 1.13.35: gaps the mutation test found
    Check(TypeShown(0, 0, 0) && TypeShown(0, 1u, 0) && !TypeShown(1, 0, 0), "type only 0: row 0 alone, beats hidden");
    Check(QuickCollect(true, 10000, 8000, 2000) && !QuickCollect(true, 10000, 8001, 2000), "quick collect: boundary");
    Check(QuickCollect(true, 1000, 0xFFFFF000ul, 2000), "quick collect: tick counter wraps");
    Check(!NpcGivesItem("npc", nullptr, "It_X", "it_x"), "npc gives: null receiver");
    Check(!NpcGivesItem("npc", "player", nullptr, "it_x") && !NpcGivesItem("npc", "player", "It_X", nullptr),
          "npc gives: null item / wanted");
    Check(!NpcGivesItem("npc", "players", "It_X", "it_x") && !NpcGivesItem("npc", "playe", "It_X", "it_x"),
          "npc gives: receiver prefix is not the player");
    Check(!NpcGivesItem("npc", "player", "It_X", "it_xy") && !NpcGivesItem("npc", "player", "It_Xy", "it_x"),
          "npc gives: item prefix");
    Check(NpcGivesItem("players", "player", "It_X", "it_x") && !NpcGivesItem("Player", "player", "It_X", "it_x"),
          "npc gives: giver 'players' is an NPC, 'Player' is not");
    Check(!PlayerGivesItem("players", "npc", "It_X") && PlayerGivesItem("player", "players", "It_X") &&
              !PlayerGivesItem("player", "playe", "It_Gold") && PlayerGivesItem("player", "npc", "It_Gol"),
          "player gives: prefixes both ways");
    {
        char buf[16];
        size_t n = AppendF(buf, sizeof(buf), 0, "%s", "abc");
        Check(n == 3 && std::strcmp(buf, "abc") == 0, "appendf: fits");
        n = AppendF(buf, sizeof(buf), n, " %s(%s)", "CloseQuest", "Long_Quest_Name");
        Check(n == 15 && std::strlen(buf) == 15 && std::strncmp(buf, "abc CloseQuest(", 15) == 0, "appendf: cut, no overflow");
        n = AppendF(buf, sizeof(buf), n, "%s", "more");
        Check(n == 15 && std::strlen(buf) == 15, "appendf: full stays full");
        Check(AppendF(buf, sizeof(buf), 99, "x") == 15 && buf[15] == 0, "appendf: length past the end");
        Check(AppendF(buf, 0, 0, "x") == 0 && AppendF(nullptr, 8, 0, "x") == 0, "appendf: no buffer");
        char big[8] = "1234567";
        Check(AppendF(big, sizeof(big), 6, "%d", 9) == 7 && std::strcmp(big, "1234569") == 0, "appendf: last byte");
    }
    {
        SAvailGate g = {0, 0};
        bool b = false;
        for (int i = 0; i < 19; ++i)
            b = AvailGate(g, 1000 + i * 100);
        Check(!b && AvailGate(g, 3000), "avail gate: 20 in a burst trips");
        SAvailGate g2 = {0, 0};
        b = false;
        for (int i = 0; i < 100; ++i) // one every 30 s (a collect): never a burst
            b = b || AvailGate(g2, 5000ul + i * 30000ul);
        Check(!b, "avail gate: rare exceptions never trip");
        SAvailGate g3 = {0, 0};
        for (int i = 0; i < 19; ++i)
            AvailGate(g3, 1000);
        Check(!AvailGate(g3, 1000 + 60001), "avail gate: window over -> count starts again");
        SAvailGate g4 = {0, 0};
        for (int i = 0; i < 19; ++i)
            AvailGate(g4, 1000);
        Check(AvailGate(g4, 1000 + 60000), "avail gate: window edge still counts");
        SAvailGate g5 = {0xFFFFFF00ul, 0};
        for (int i = 0; i < 19; ++i)
            AvailGate(g5, 0xFFFFFF00ul + i);
        Check(AvailGate(g5, 100), "avail gate: tick counter wraps");
        SAvailGate g6 = {0, 0};
        Check(AvailGate(g6, 0, 1) && !AvailGate(g6 = {0, 0}, 0, 2), "avail gate: max");
    }
    // 1.13.47: secondary NPC of the talk = source of the item
    Check(CondNpcIsSource(0, false) && !CondNpcIsSource(1, false) && !CondNpcIsSource(0, true), "cond npc: source");
    Check(CondNpcAction(L"Белый олень", L"Шкура белого оленя") == L"убить Белый олень и снять Шкура белого оленя",
          "cond npc: action");
    // 1.13.46: cond items missing
    Check(CondItemsMissing({{0, 1}}) && CondItemsMissing({{3, 3}, {1, 2}}), "cond items: missing");
    Check(!CondItemsMissing({}) && !CondItemsMissing({{1, 1}, {5, 2}}), "cond items: all there");
    Check(!CondItemsMissing({{-1, 1}}), "cond items: unknown item skipped");
    Check(!CondItemsMissing({{1, 0}}) && CondItemsMissing({{0, 0}}), "cond items: amount unknown = 1");
    // 1.13.45: paint stage
    Check(StageText("collect", "targets") == "collect after targets", "stage: collect section");
    Check(StageText("world draw", "") == "world draw" && StageText(nullptr, nullptr) == "?", "stage: plain / none");
    // 1.13.44: group click
    Check(GroupClickAction(1, false, false) == 0, "group: one quest -> focus");
    Check(GroupClickAction(3, false, false) == 1, "group: several quests -> zoom");
    Check(GroupClickAction(3, false, true) == 0, "group: max zoom -> focus");
    Check(GroupClickAction(1, true, false) == 1 && GroupClickAction(0, false, true) == 1, "group: focused / empty -> zoom");
    Check(GroupTip(2, 2, 0) == L"Здесь 2 NPC, квестов: 2 (щелчок — только этот квест)", "group tip focus");
    Check(GroupTip(3, 5, 1) == L"Здесь 3 NPC, квестов: 5 (щелчок — приблизить)", "group tip zoom");
    // 1.13.41: world marker count
    Check(WorldCount(0) == 1 && WorldCount(2) == 3 && WorldCount(-1) == 1, "world count");
    Check(!CountShown(WorldCount(0)) && CountShown(WorldCount(1)), "world count shown from 2");
    // 1.13.39: an NPC carries the item
    Check(CarriedAction(0, L"Камень", L"Рунак") == L"украсть или отнять Камень у Рунак", "carried: steal");
    Check(CarriedAction(1, L"Камень", L"Рунак") == L"получить Камень у Рунак (разговор)", "carried: a talk gives it");
    Check(CarriedAction(2, L"Камень", L"Рунак") == L"потом: получить Камень у Рунак (разговор пока недоступен)",
          "carried: the talk is not open yet");
    Check(CarriedAction(0, L"", L"Рунак") == L"украсть или отнять у Рунак", "carried: find list, no item");
    Check(CarriedIcon(0) == ETI_Plunder && CarriedIcon(1) == ETI_Item && CarriedIcon(2) == ETI_Item, "carried: icon");
    Check(TalkNeedsItem({"it_a", "it_druidstone"}, "it_druidstone") && !TalkNeedsItem({"it_a"}, "it_druidstone") &&
              !TalkNeedsItem({}, "it_druidstone"),
          "carried: a talk that needs the item is a turn-in");
    Check(CarriedLater(2) && !CarriedLater(1) && !CarriedLater(0), "carried: grey only when later");
    Check(CarriedByNpc(true, 0) && !CarriedByNpc(true, 1) && !CarriedByNpc(true, 2) && !CarriedByNpc(false, 0),
          "carried: npc, normal stack only");
    // 1.13.38: script facts
    {
        SScriptFacts f;
        AddScriptLine(f, "Say", "npc", "player", "It_X");
        AddScriptLine(f, "give", "Player", "NPC", "It_FiremageCup_Blessed");
        AddScriptLine(f, "Give", "player", "npc", "It_Other");
        AddScriptLine(f, "GiveXP", "player", "", "150");
        AddScriptLine(f, "GIVEXP", nullptr, nullptr, "50");
        AddScriptLine(f, "GiveXP", nullptr, nullptr, nullptr);
        Check(f.strPlayerGives == "It_FiremageCup_Blessed", "facts: first item the player gives, as written");
        Check(f.iXP == 200, "facts: XP summed, case of the command ignored");
        Check(f.arrNpcGives.empty(), "facts: nothing given to the player yet");
        AddScriptLine(f, "Give", "Kerth", "player", "It_Sword_PureOre");
        AddScriptLine(f, "Give", "", "PLAYER", "It_Gold");
        AddScriptLine(f, "Give", "npc", "player", "");
        AddScriptLine(f, "Give", "npc", "player", nullptr);
        AddScriptLine(f, "Give", "player", "player", "It_Y");
        Check(f.arrNpcGives.size() == 2 && f.arrNpcGives[0] == "it_sword_pureore" && f.arrNpcGives[1] == "it_gold",
              "facts: items given to the player, lower case");
        Check(FactsGive(f, "it_sword_pureore") && !FactsGive(f, "It_Sword_PureOre") && !FactsGive(f, "it_sword"),
              "facts: lookup by the lower-case name");
        SScriptFacts g;
        AddScriptLine(g, "Give", "player", "npc", "It_Gold");
        AddScriptLine(g, nullptr, "player", "npc", "It_Z");
        Check(g.strPlayerGives.empty() && g.arrNpcGives.empty(), "facts: gold / no command ignored");
        Check(EqNoCase("Give", "gIVE") && !EqNoCase("Give", "GiveXP") && !EqNoCase(nullptr, "a") && EqNoCase("", ""),
              "eq no case");
        Check(LowerAscii("It_ABC_z1") == "it_abc_z1" && LowerAscii(nullptr).empty(), "lower ascii");
        int a = 0, b = 0;
        Check(SameList({3, &a, &b}, {3, &a, &b}) && !SameList({3, &a, &b}, {4, &a, &b}) &&
                  !SameList({3, &a, &b}, {3, &b, &b}) && !SameList({3, &a, &b}, {3, &a, &a}),
              "same talk list");
    }
    // 1.13.37: collect profile
    Check(LapsText({{"quests", 40.0}, {"tiny", 0.4}, {"targets", 10.0}}, 100.0) == "quests 40.0 (40%), targets 10.0 (10%)",
          "laps text: parts, small ones left out");
    Check(LapsText({{"a", 2.0}}, 0.0) == "a 2.0 (0%)" && LapsText({}, 5.0).empty(), "laps text: no total / empty");
    Check(LapsText({{"a", 0.5}}, 1.0, 0.0) == "a 0.5 (50%)", "laps text: min 0 keeps all");
    // 1.13.36: same-name kill targets
    Check(KillMarks(11, 9, 2) == 2 && KillMarks(11, 9, 7) == 2 && KillMarks(11, 0, 9) == 5, "kill marks: left / max");
    Check(KillMarks(11, 11, 3) == 0 && KillMarks(11, 12, 3) == 0 && KillMarks(3, 0, 0) == 0, "kill marks: none");
    Check(KillMarks(0, 0, 4) == 1 && KillMarks(5, -1, 9) == 5 && KillMarks(11, 9, 2, 1) == 1, "kill marks: no amount / max");
    // 1.13.36: only this layer
    Check(KindShown(2, false, 2) && !KindShown(1, true, 2) && KindShown(0, false, 0) && !KindShown(1, true, 0),
          "kind only: that layer alone, its box ignored");
    Check(KindShown(1, true, -1) && !KindShown(1, false, -1), "kind only off: the box decides");
    Check(LegendBoxHit(10, 40) && !LegendBoxHit(40, 40) && !LegendBoxHit(90, 40), "legend box hit");
    Check(ToggleOnly(-1, 2) == 2 && ToggleOnly(2, 2) == -1 && ToggleOnly(2, 3) == 3 && ToggleOnly(-1, 0) == 0,
          "toggle only");
    // 1.13.48: offer that opens after ordinary talks in the same dialogue (Cronos, "Жрецы ужаса")
    {
        SScriptFacts f;
        AddScriptLine(f, "SetGameEvent", "", "", "CronosWorry");
        AddScriptLine(f, "SetGameEvent", "", "", "");
        AddScriptLine(f, "Say", "npc", "", "x");
        Check(f.arrSetsEvents.size() == 1 && f.arrSetsEvents[0] == "cronosworry", "facts: SetGameEvent read, empty skipped");
        auto Lead = [](char const *n, std::vector<std::string> sets, bool open, bool done, bool clean,
                       std::vector<std::string> miss) {
            SLeadTalk t;
            t.strName = n, t.arrSets = sets, t.bOpenNow = open, t.bDone = done, t.bClean = clean, t.arrMissing = miss;
            return t;
        };
        // Cronos: TellInformation open now -> sets cronoctellinformation -> Worry -> sets cronosworry -> offer
        std::vector<SLeadTalk> cronos = {
            Lead("cronostellinformation", {"cronoctellinformation"}, true, false, true, {}),
            Lead("cronosworry", {"cronosworry"}, false, false, true, {"cronoctellinformation"})};
        Check(FactsObtainable({"cronosworry"}, cronos), "chain: two steps through open talk");
        Check(ChainOfferShown(false, false, true, false, {"cronosworry"}, cronos), "chain offer shown (Cronos)");
        Check(!ChainOfferShown(true, false, true, false, {"cronosworry"}, cronos), "chain offer: already had");
        Check(ChainOfferShown(true, true, true, false, {"cronosworry"}, cronos), "chain offer: permanent counts");
        Check(!ChainOfferShown(false, false, false, false, {"cronosworry"}, cronos), "chain offer: other conditions");
        Check(!ChainOfferShown(false, false, true, true, {"cronosworry"}, cronos), "chain offer: knows-not hit");
        Check(!ChainOfferShown(false, false, true, false, {}, cronos), "chain offer: nothing missing = blocked elsewhere");
        Check(!FactsObtainable({"cronosworry", "other"}, cronos), "chain: every fact needed");
        Check(LeadProvides(cronos[1], "cronosworry") && LeadProvides(Lead("x_talk", {}, true, false, true, {}), "x_talk"),
              "lead provides: event or own name");
        std::vector<SLeadTalk> closed = {Lead("a", {"ev"}, false, false, true, {"never"})};
        Check(!FactsObtainable({"ev"}, closed), "chain: lead needs a fact nobody sets");
        closed[0] = Lead("a", {"ev"}, false, false, false, {"x"});
        closed.push_back(Lead("b", {"x"}, true, false, true, {}));
        Check(!FactsObtainable({"ev"}, closed), "chain: lead blocked by other conditions");
        std::vector<SLeadTalk> done = {Lead("a", {"ev"}, true, true, true, {})};
        Check(!FactsObtainable({"ev"}, done), "chain: talk already had does not set it again");
        std::vector<SLeadTalk> loop = {Lead("a", {"x"}, false, false, true, {"y"}),
                                       Lead("b", {"y"}, false, false, true, {"x"})};
        Check(!FactsObtainable({"x"}, loop), "chain: loop ends (depth)");
        std::vector<std::string> w = {"a"};
        AddWantedFacts({"a", "b"}, w);
        Check(w.size() == 2 && w[1] == "b", "wanted facts: no duplicates");
        // 1.13.49: Kan - the first talk needs reputation (PoliticalFriend 25), the engine still says available
        Check(LeadOpenNow(true, 3) && !LeadOpenNow(false, 3), "lead open: ordinary talk follows the engine");
        Check(!LeadOpenNow(true, 25) && !LeadOpenNow(true, 24), "lead open: reputation talk is not open");
        std::vector<SLeadTalk> kan = {
            Lead("skalveram31009", {"kan_allowed"}, LeadOpenNow(true, 25), false, false, {}),
            Lead("skalveram31010", {"kan_offer"}, false, false, true, {"kan_allowed"})};
        Check(!ChainOfferShown(false, false, true, false, {"kan_offer"}, kan), "chain offer: Kan needs reputation first");
        // Sven: WhoIsSven -> SvenAboutBolts -> SvenAboutQuest -> offer (three steps)
        std::vector<SLeadTalk> sven = {
            Lead("whoissven", {"svenfromnordmar"}, true, false, true, {}),
            Lead("svenaboutbolts", {"svencancraftdeathbolts"}, false, false, true, {"svenfromnordmar"}),
            Lead("svenaboutquest", {"svenneedswordraw"}, false, false, true, {"svencancraftdeathbolts"})};
        Check(ChainOfferShown(false, false, true, false, {"svenneedswordraw"}, sven), "chain offer: Sven, three steps");
    }
    // 1.13.50: Gebert's daily duel - a cycle of permanent talks
    {
        SScriptFacts f;
        AddScriptLine(f, "Say", "npc", "", "");
        AddScriptLine(f, "GiveXP", "", "", "10");
        AddScriptLine(f, "OpenQuest", "", "", "Gebert_Report_Arena");
        AddScriptLine(f, "RunQuest", "", "", "Gebert_Report_Arena");
        AddScriptLine(f, "RunQuest", "", "", "");
        Check(f.arrStartsQuests.size() == 2 && f.arrStartsQuests[0] == "gebert_report_arena", "facts: Open/RunQuest read");
        // edges from the game data (Infos.m08 / m18), World_MCP talks are left out by the caller
        std::vector<SQuestEdge> edges = {
            {"gebert_arena_04", "gebert_report_arena", false},          // KapDun_City_Gebert_13 (Success)
            {"gebert_report_arena", "gebert_arena_04", true},           // KapDun_City_Gebert_16 (Overtime)
            {"brant_report_provision_01", "brant_report_provision_02", true},
            {"brant_report_provision_02", "brant_report_provision_01", true},
            {"loreta_report_food", "loreta_report_food", true},         // self loop, Overtime
            {"kingsguard_defeat_him", "kingsguard_defeat_him", false},  // rematch after a lost fight (cond 20)
            {"traderarmin_report_loan", "traderarmin_report_loan", false},
            {"jerry_defeat_him", "jerry_report_money_a", false},
            {"chain_a", "chain_b", true},                               // daily edge without a way back
        };
        std::set<std::string> rep = RepeatQuests(edges);
        Check(rep.count("gebert_arena_04") && rep.count("gebert_report_arena"), "repeat: Gebert's duel cycle");
        Check(rep.count("brant_report_provision_01") && rep.count("brant_report_provision_02") &&
                  rep.count("loreta_report_food"),
              "repeat: Brant provisions, Loreta food");
        Check(!rep.count("kingsguard_defeat_him") && !rep.count("traderarmin_report_loan"),
              "repeat: rematch and loan are not daily");
        Check(!rep.count("jerry_defeat_him") && !rep.count("jerry_report_money_a"), "repeat: no cycle");
        Check(!rep.count("chain_a") && !rep.count("chain_b"), "repeat: daily edge without a way back");
        Check(rep.size() == 5, "repeat: nothing else");
        Check(RepeatQuests({{"", "x", true}, {"x", "", true}}).empty(), "repeat: empty names ignored");
        Check(RepeatAction(L"поговорить с Геберт") == L"повторяется: поговорить с Геберт", "repeat action: prefix");
        Check(RepeatAction(L"повторяется: x") == L"повторяется: x", "repeat action: not twice");
        // 1.13.52: an entry moved into its umbrella quest keeps its own cycle
        Check(RepeatCycleKey(rep, "gebert_report_arena", "") == "gebert_report_arena", "repeat key: own quest");
        Check(RepeatCycleKey(rep, "kapdun_arena", "gebert_report_arena") == "gebert_report_arena",
              "repeat key: sub-quest moved into an umbrella");
        Check(RepeatCycleKey(rep, "loreta_report_food", "jerry_defeat_him") == "loreta_report_food",
              "repeat key: umbrella in a cycle wins");
        Check(RepeatCycleKey(rep, "kapdun_arena", "jerry_defeat_him").empty(), "repeat key: neither in a cycle");
        Check(RepeatCycleKey(rep, "kapdun_arena", "").empty(), "repeat key: not moved, not in a cycle");
        Check(RepeatCycleKey({}, "", "").empty(), "repeat key: empty");
    }
    {
        SBadInfos bad;
        Check(!IsBadInfo(bad, 0x1000), "bad infos: empty set knows nothing");
        Check(MarkBadInfo(bad, 0x1000) && IsBadInfo(bad, 0x1000), "bad infos: a new one is added and known");
        Check(!MarkBadInfo(bad, 0x1000), "bad infos: the same info again is not new (no second count toward the gate)");
        Check(!IsBadInfo(bad, 0x2000), "bad infos: another info is not affected");
        // 2 broken infos, 30 collections: only 2 counted, the gate never trips (before 1.13.55: 60 exceptions -> off)
        SBadInfos b2;
        SAvailGate g = {0, 0};
        bool tripped = false;
        for (int c = 0; c < 30; c++)
            for (unsigned long a = 0x5000; a < 0x5002; a++)
                if (!IsBadInfo(b2, a) && MarkBadInfo(b2, a))
                    tripped = tripped || AvailGate(g, 1000ul + c * 4000ul);
        Check(!tripped, "bad infos: 2 broken talks over 30 collections do not trip the burst gate");
    }
    // 1.13.57: another talk list (a loaded save) forgets the broken talks and the burst count
    {
        int a = 0, b = 0, c = 0;
        SListSig known = {-1, nullptr, nullptr};
        SBadInfos bad;
        SAvailGate g = {0, 0};
        Check(NewTalkList({3, &a, &b}, known, bad, g) && SameList(known, {3, &a, &b}), "talk list: the first one is new");
        MarkBadInfo(bad, 0x1000);
        AvailGate(g, 1000);
        Check(!NewTalkList({3, &a, &b}, known, bad, g) && IsBadInfo(bad, 0x1000) && g.uCount == 1,
              "talk list: the same one keeps the broken talks");
        Check(NewTalkList({3, &a, &c}, known, bad, g) && !IsBadInfo(bad, 0x1000) && g.uCount == 0,
              "talk list: another one forgets them (reused addresses)");
        SBadInfos many;
        SAvailGate g2 = {0, 0};
        bool trip = false;
        for (unsigned long i = 0; i + 1 < kAvailMaxBroken; i++)
            trip = trip || (MarkBadInfo(many, i + 1) && AvailGate(g2, 1000, kAvailMaxBroken));
        Check(!trip && kAvailMaxBroken >= 100, "talk list: a modpack with many broken talks keeps its markers");
        Check(AvailGate(g2, 1000, kAvailMaxBroken), "talk list: the limit still exists");
    }
    // 1.13.57: no ghost click when the map opens
    {
        SClick c;
        Check(!ClickEnds(c, false, true, false), "click: nothing pressed yet");
        MapOpened(c);
        Check(!ClickEnds(c, false, true, false), "click: button up in the first frame is no click");
        Check(!DragAllowed(c, true, true), "click: a button held while opening does not drag");
        Check(!PressBegins(c, true, true) && !ClickEnds(c, false, true, false), "click: held while opening, then let go");
        Check(PressBegins(c, true, false) && DragAllowed(c, true, true) && ClickEnds(c, false, true, false),
              "click: press and release in the map");
        Check(!ClickEnds(c, false, true, true), "click: the end of a drag is no click");
        Check(!ClickEnds(c, true, true, false) && !ClickEnds(c, false, false, false), "click: only the release edge");
        MapOpened(c);
        Check(!ClickEnds(c, false, true, false), "click: reopened map forgets the old press");
    }
    std::printf("%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}

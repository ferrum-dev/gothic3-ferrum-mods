// ResistanceHudLogic.h - everything of Script_ResistanceHUD.dll that does not need the game (unit-tested offline).
//
// Where the numbers come from (Script_NewBalance.dll of Union+ "TotalRebalance", disassembled 2026-12-08):
//   NewBalance keeps a table  std::map<bCString key, int level[7]>  (131 entries: SwampGolem, FireDemon,
//   SimpleSkeleton, OrcWarriorArmor, ...). A lookup function (fastcall: ecx = Entity const *, edx = gEDamageType)
//   takes the victim's gCNPC_PS::RoleDescription and returns a level of the first key it contains, 1 if none
//   matches. The table's first two columns are Blade, Impact (its jump table swaps them: Impact -> level[1],
//   Blade -> level[0]); the rest follow gEDamageType. The mod passes the damage type, so it gets the right one. AssessHit then multiplies the damage by the level:
//       0 -> x0 (immune)   1 -> x1   2 -> x1.5   3 -> x0.5   4 -> x1.25   5 -> x0.75
//   Columns: gEDamageType 1 Impact, 2 Blade, 3 Missile, 4 Fire, 5 Ice, 6 Lightning (7 Physics is not shown).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace reshud
{

enum EColumn
{
    EColumn_Impact = 0,
    EColumn_Blade,
    EColumn_Missile,
    EColumn_Fire,
    EColumn_Ice,
    EColumn_Lightning,
    EColumn_Count
};

// gEDamageType value of a column (gEDamageType_Impact = 1 ... gEDamageType_Lightning = 6).
inline int DamageTypeOfColumn(int a_iColumn)
{
    return a_iColumn + 1;
}

enum EKind
{
    EKind_Normal = 0, // x1
    EKind_Weak,       // takes more damage (x1.25, x1.5)
    EKind_Resist,     // takes less damage (x0.75, x0.5)
    EKind_Immune      // x0
};

struct SLevel
{
    int iPercent; // damage taken in percent: 0, 50, 75, 100, 125, 150
    EKind eKind;
};

// Same mapping as NewBalance's AssessHit; unknown levels count as x1 (NewBalance does the same).
inline SLevel DescribeLevel(int a_iLevel)
{
    switch (a_iLevel)
    {
    case 0: return {0, EKind_Immune};
    case 2: return {150, EKind_Weak};
    case 3: return {50, EKind_Resist};
    case 4: return {125, EKind_Weak};
    case 5: return {75, EKind_Resist};
    default: return {100, EKind_Normal};
    }
}

enum ELanguage
{
    ELanguage_Russian = 0,
    ELanguage_English = 1
};

inline wchar_t const *ColumnLabel(int a_iColumn, int a_iLanguage)
{
    static wchar_t const *const s_arrRu[EColumn_Count] = {
        L"\x0414\x0440\x043E\x0431.",                         // Дроб.
        L"\x0420\x0443\x0431.",                               // Руб.
        L"\x041F\x0440\x043E\x043D\x0438\x043A.",             // Проник. (в игре «Проникающий урон»: луки, арбалеты, копья)
        L"\x041E\x0433\x043E\x043D\x044C",                    // Огонь
        L"\x041B\x0451\x0434",                                // Лёд
        L"\x041C\x043E\x043B\x043D\x0438\x044F"};             // Молния
    static wchar_t const *const s_arrEn[EColumn_Count] = {L"Blunt", L"Edge", L"Missile", L"Fire", L"Ice",
                                                          L"Lightning"};
    if (a_iColumn < 0 || a_iColumn >= EColumn_Count)
        return L"?";
    return a_iLanguage == ELanguage_English ? s_arrEn[a_iColumn] : s_arrRu[a_iColumn];
}

// "x1.5" with the multiplication sign; "0" -> immune word.
inline std::wstring MultiplierText(SLevel const &a_Level, int a_iLanguage)
{
    if (a_Level.eKind == EKind_Immune)
        return a_iLanguage == ELanguage_English ? L"immune" : L"\x0438\x043C\x043C\x0443\x043D"; // иммун
    wchar_t strBuf[16];
    int iWhole = a_Level.iPercent / 100;
    int iFrac = a_Level.iPercent % 100;
    if (iFrac == 0)
        std::swprintf(strBuf, 16, L"\x00D7%d", iWhole);
    else if (iFrac % 10 == 0)
        std::swprintf(strBuf, 16, L"\x00D7%d.%d", iWhole, iFrac / 10);
    else
        std::swprintf(strBuf, 16, L"\x00D7%d.%02d", iWhole, iFrac);
    return strBuf;
}

// One piece of the line under the health bar, e.g. "Огонь ×1.5".
struct SSegment
{
    std::wstring strText;
    EKind eKind;
};

// Text shown when every damage type is x1 (and ShowNormal is off).
inline wchar_t const *StandardText(int a_iLanguage)
{
    return a_iLanguage == ELanguage_English
               ? L"Standard resistances"
               // Стандартные сопротивления
               : L"\x0421\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 "
                 L"\x0441\x043E\x043F\x0440\x043E\x0442\x0438\x0432\x043B\x0435\x043D\x0438\x044F";
}

// Builds the pieces in column order. Columns with x1 are left out unless a_bShowNormal; if that leaves nothing,
// one piece StandardText() is returned instead. Returns the number of pieces written (1..EColumn_Count).
inline int BuildSegments(int const (&a_arrLevels)[EColumn_Count], bool a_bShowNormal, int a_iLanguage,
                         SSegment (&a_arrOut)[EColumn_Count])
{
    int iCount = 0;
    for (int i = 0; i < EColumn_Count; i++)
    {
        SLevel Level = DescribeLevel(a_arrLevels[i]);
        if (Level.eKind == EKind_Normal && !a_bShowNormal)
            continue;
        std::wstring strText = ColumnLabel(i, a_iLanguage);
        strText += (Level.eKind == EKind_Immune) ? L": " : L" ";
        strText += MultiplierText(Level, a_iLanguage);
        a_arrOut[iCount].strText = strText;
        a_arrOut[iCount].eKind = Level.eKind;
        iCount++;
    }
    if (iCount == 0)
    {
        a_arrOut[0].strText = StandardText(a_iLanguage);
        a_arrOut[0].eKind = EKind_Normal;
        iCount = 1;
    }
    return iCount;
}

// --- settings (Ini\ResistanceHUD.ini, section [Main]) ---------------------------------------------------------

// When the line is shown (ShowMode in the ini, 0/1/2 in the F10 menu).
enum EShowMode
{
    EShowMode_Always = 0, // whenever the target's health bar is on screen
    EShowMode_Hold = 1,   // only while ShowKey is held down
    EShowMode_Toggle = 2  // ShowKey switches the line on and off
};

inline int ParseShowMode(char const *a_str)
{
    if (!a_str)
        return EShowMode_Always;
    while (*a_str == ' ' || *a_str == '\t')
        a_str++;
    char c = a_str[0];
    if (c == '1' || c == 'h' || c == 'H')
        return EShowMode_Hold;
    if (c == '2' || c == 't' || c == 'T')
        return EShowMode_Toggle;
    return EShowMode_Always;
}

inline char const *ShowModeName(int a_iMode)
{
    return a_iMode == EShowMode_Hold ? "hold" : a_iMode == EShowMode_Toggle ? "toggle" : "always";
}

inline bool IsValidShowMode(int a_iMode)
{
    return a_iMode >= EShowMode_Always && a_iMode <= EShowMode_Toggle;
}

// Key polled once per HUD frame. Toggle flips on the press (down edge); a key already held when the mode is
// switched to "toggle" does not flip it until it is pressed again.
struct SShowKeyState
{
    bool bWasDown = false;
    bool bToggledOn = false;

    // Returns whether the line may be shown this frame.
    bool Update(int a_iMode, bool a_bDown)
    {
        bool bPressed = a_bDown && !bWasDown;
        bWasDown = a_bDown;
        if (a_iMode == EShowMode_Hold)
            return a_bDown;
        if (a_iMode == EShowMode_Toggle)
        {
            if (bPressed)
                bToggledOn = !bToggledOn;
            return bToggledOn;
        }
        return true;
    }
};

// Key name as in the ini (engine names: "LEFT ALT", "TAB", "F", "NUM 5"...): trimmed, upper case, single spaces,
// a trailing ";comment" cut off. Empty -> a_strDefault.
inline void NormalizeKeyName(char const *a_str, char const *a_strDefault, char (&a_strOut)[32])
{
    size_t n = 0;
    bool bSpace = false;
    for (char const *p = a_str ? a_str : ""; *p && n + 1 < sizeof(a_strOut); p++)
    {
        char c = *p;
        if (c == ';')
            break;
        if (c == ' ' || c == '\t')
        {
            bSpace = n > 0;
            continue;
        }
        if (bSpace && n + 2 < sizeof(a_strOut))
            a_strOut[n++] = ' ';
        bSpace = false;
        a_strOut[n++] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
    }
    a_strOut[n] = 0;
    if (n == 0)
    {
        std::strncpy(a_strOut, a_strDefault, sizeof(a_strOut) - 1);
        a_strOut[sizeof(a_strOut) - 1] = 0;
    }
}

struct SSettings
{
    bool bEnabled = true;
    int iShowMode = EShowMode_Always;
    char strShowKey[32] = "LEFT ALT"; // engine key name from the ini
    int iShowKeyCode = 0;             // eCInpShared::eEKeyboardStateOffset, resolved by the mod (0 = none)
    bool bShowNormal = false; // also list x1 columns
    int iLanguage = ELanguage_Russian;
    int iFontSize = 16;
    bool bFontBold = true;
    int iOffsetY = 4; // pixels below the health bar
    char strFontName[64] = "Arial";
};

inline bool ParseBool(char const *a_str, bool a_bDefault)
{
    if (!a_str || !*a_str)
        return a_bDefault;
    char c = a_str[0];
    if (c == '1' || c == 't' || c == 'T' || c == 'y' || c == 'Y')
        return true;
    if (c == '0' || c == 'f' || c == 'F' || c == 'n' || c == 'N')
        return false;
    return a_bDefault;
}

inline int ParseInt(char const *a_str, int a_iDefault)
{
    if (!a_str || !*a_str)
        return a_iDefault;
    char *pEnd = nullptr;
    long l = std::strtol(a_str, &pEnd, 10);
    if (pEnd == a_str)
        return a_iDefault;
    while (*pEnd == ' ' || *pEnd == '\t')
        pEnd++;
    if (*pEnd && *pEnd != ';')
        return a_iDefault;
    return static_cast<int>(l);
}

inline int ParseLanguage(char const *a_str)
{
    if (a_str && (a_str[0] == 'e' || a_str[0] == 'E'))
        return ELanguage_English;
    return ELanguage_Russian;
}

inline char const *LanguageName(int a_iLanguage)
{
    return a_iLanguage == ELanguage_English ? "en" : "ru";
}

inline int ClampFontSize(int a_iSize)
{
    return a_iSize < 8 ? 8 : a_iSize > 48 ? 48 : a_iSize;
}

inline int ClampOffsetY(int a_iOffset)
{
    return a_iOffset < -100 ? -100 : a_iOffset > 200 ? 200 : a_iOffset;
}

// --- finding NewBalance's lookup function ---------------------------------------------------------------------

// Signature of the lookup at Script_NewBalance.dll+0x29E10 (version of 23.09.2026). -1 = any byte
// (relocated addresses: imports, the map pointer, string constants).
// Contains "8B 46 34 8B 40 1C" = Entity::NPC -> gCNPC_PS::RoleDescription, i.e. the layout the mod relies on.
static int const g_arrLookupSignature[] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x56, 0xFF, 0x35, -1,   -1,   -1,   -1,   0x89, 0x55, 0xF4, 0x8B, 0xF1,
    0xFF, 0x15, -1,   -1,   -1,   -1,   0x84, 0xC0, 0x74, 0x0A, 0xB8, 0x01, 0x00, 0x00, 0x00, 0x5E, 0x8B, 0xE5,
    0x5D, 0xC3, 0x8B, 0x46, 0x34, 0x8B, 0x40, 0x1C, 0x85, 0xC0, 0x74, 0x08, 0x80, 0x38, 0x00, 0x74, 0x03, 0x50,
    0xEB, 0x05, 0x68, -1,   -1,   -1,   -1,   0x8D, 0x4D, 0xFC, 0xFF, 0x15, -1,   -1,   -1,   -1,   0x53, 0x68,
    -1,   -1,   -1,   -1,   0x8D, 0x4D, 0xFC, 0xFF, 0x15, -1,   -1,   -1,   -1,   0x8B, 0x1D, -1,   -1,   -1,
    -1,   0x84, 0xC0, 0x74, 0x12, 0x8D, 0x4D, 0xFC, 0xBE, 0x01, 0x00, 0x00, 0x00, 0xFF, 0xD3, 0x5B, 0x8B, 0xC6,
    0x5E, 0x8B, 0xE5, 0x5D, 0xC3, 0x8B, 0x35, -1,   -1,   -1,   -1,   0x57, 0x8B, 0x36, 0x80, 0x7E, 0x0D, 0x00,
    0x75, 0x72};
static size_t const g_uLookupSignatureSize = sizeof(g_arrLookupSignature) / sizeof(g_arrLookupSignature[0]);

// All offsets in [a_pData, a_pData + a_uSize) where the signature matches. Writes up to a_uMax hits,
// returns the total number of hits (a single hit is required).
inline size_t FindSignature(unsigned char const *a_pData, size_t a_uSize, size_t *a_pHits, size_t a_uMax)
{
    size_t uFound = 0;
    if (a_uSize < g_uLookupSignatureSize)
        return 0;
    for (size_t o = 0; o + g_uLookupSignatureSize <= a_uSize; o++)
    {
        size_t i = 0;
        for (; i < g_uLookupSignatureSize; i++)
            if (g_arrLookupSignature[i] >= 0 && a_pData[o + i] != static_cast<unsigned char>(g_arrLookupSignature[i]))
                break;
        if (i == g_uLookupSignatureSize)
        {
            if (uFound < a_uMax)
                a_pHits[uFound] = o;
            uFound++;
        }
    }
    return uFound;
}

} // namespace reshud

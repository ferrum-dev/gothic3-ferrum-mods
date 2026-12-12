// Offline unit test for SelfCheck.h (x86, runs outside the game).
// Read-only: it never writes to process memory. It loads a system DLL and compares it with
//   a) the real file on disk               -> expect no modified ranges,
//   b) a copy of the file with one changed code byte (in a temp folder) -> expect exactly one modified range,
//      reported as CONFLICT when watched, as plain "modified" when not watched.
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../mod/SelfCheck.h"

static int g_iConflictLines = 0;
static int g_iModifiedLines = 0;
static int g_iFails = 0;

static void TestLog(char const *a_strFormat, ...)
{
    char strLine[512];
    va_list args;
    va_start(args, a_strFormat);
    std::vsnprintf(strLine, sizeof(strLine), a_strFormat, args);
    va_end(args);
    std::printf("    log: %s\n", strLine);
    if (std::strstr(strLine, "CONFLICT"))
        g_iConflictLines++;
    if (std::strstr(strLine, "modified by another mod"))
        g_iModifiedLines++;
}

static void Reset()
{
    g_iConflictLines = g_iModifiedLines = 0;
}

static void Check(bool a_bOk, char const *a_strWhat)
{
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
    if (!a_bOk)
        g_iFails++;
}

static long RvaToFileOffset(std::vector<BYTE> const &a_arrFile, DWORD a_uRva)
{
    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(a_arrFile.data());
    auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(a_arrFile.data() + pDos->e_lfanew);
    auto const *pSec = IMAGE_FIRST_SECTION(pNt);
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++)
        if (a_uRva >= pSec[i].VirtualAddress && a_uRva < pSec[i].VirtualAddress + pSec[i].SizeOfRawData)
            return static_cast<long>(a_uRva - pSec[i].VirtualAddress + pSec[i].PointerToRawData);
    return -1;
}

int main(int argc, char **argv)
{
    char const *strTempDir = argc > 1 ? argv[1] : ".";
    char strDll[MAX_PATH];
    ::GetSystemWow64DirectoryA(strDll, MAX_PATH);
    lstrcatA(strDll, "\\version.dll");

    HMODULE hMod = ::LoadLibraryExA(strDll, nullptr, 0);
    Check(hMod != nullptr, "load SysWOW64\\version.dll");
    if (!hMod)
        return 1;

    // a) Compare with the real file: nothing modified (checks that relocations and the IAT are handled).
    Reset();
    int iHits = selfcheck::ScanModule(hMod, "version", nullptr, 0, 0, &TestLog);
    Check(iHits == 0 && g_iModifiedLines == 0 && g_iConflictLines == 0, "real file -> 0 modified ranges");

    // b) Copy of the file with one byte changed inside an exported function.
    FILE *pIn = std::fopen(strDll, "rb");
    Check(pIn != nullptr, "read original file");
    if (!pIn)
        return 1;
    std::fseek(pIn, 0, SEEK_END);
    std::vector<BYTE> arrFile(static_cast<size_t>(std::ftell(pIn)));
    std::fseek(pIn, 0, SEEK_SET);
    std::fread(arrFile.data(), 1, arrFile.size(), pIn);
    std::fclose(pIn);

    BYTE const *pFunc = reinterpret_cast<BYTE const *>(::GetProcAddress(hMod, "GetFileVersionInfoSizeW"));
    DWORD uFuncRva = static_cast<DWORD>(pFunc - reinterpret_cast<BYTE const *>(hMod));
    long iOff = RvaToFileOffset(arrFile, uFuncRva + 2);
    Check(pFunc != nullptr && iOff > 0, "locate GetFileVersionInfoSizeW in the file");
    arrFile[iOff] ^= 0xFF;

    char strCopy[MAX_PATH];
    std::snprintf(strCopy, MAX_PATH, "%s\\version_modified_copy.bin", strTempDir);
    FILE *pOut = std::fopen(strCopy, "wb");
    Check(pOut != nullptr, "write modified copy to temp folder");
    if (!pOut)
        return 1;
    std::fwrite(arrFile.data(), 1, arrFile.size(), pOut);
    std::fclose(pOut);

    selfcheck::SWatchedRange arrWatched[] = {{uFuncRva, uFuncRva + 8, "GetFileVersionInfoSizeW"}};

    Reset();
    iHits = selfcheck::ScanModule(hMod, "version", arrWatched, 1, 0, &TestLog, strCopy);
    Check(iHits == 1 && g_iConflictLines == 1, "changed watched byte -> 1 CONFLICT");

    Reset();
    iHits = selfcheck::ScanModule(hMod, "version", nullptr, 0, 0, &TestLog, strCopy);
    Check(iHits == 0 && g_iModifiedLines == 1 && g_iConflictLines == 0, "changed unwatched byte -> 1 modified, 0 conflicts");

    Reset();
    iHits = selfcheck::ScanModule(hMod, "version", arrWatched, 1, uFuncRva, &TestLog, strCopy);
    Check(iHits == 0 && g_iConflictLines == 0, "range marked as own patch -> not a conflict");

    std::remove(strCopy);
    std::printf("\n%d FAIL\n", g_iFails);
    return g_iFails;
}

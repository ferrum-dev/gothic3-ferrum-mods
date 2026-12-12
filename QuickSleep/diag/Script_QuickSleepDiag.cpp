// Script_QuickSleepDiag.dll - diagnostic-only Gothic 3 script DLL for the QuickSleep mod.
// It changes NO game behaviour: every hook writes to the log and then calls the original function unchanged.
// Log file: QuickSleep_debug.log in the game folder.
//
// Goal: find out what happens between "click on a bed" and "dialog closed":
//   - which dialog session starts (StartInfoManager self/other),
//   - which entries the sleep menu offers (ShowDialogManager -> available infos, with their script lines),
//   - what an entry such as "Sleep until the next morning" executes (ExecuteDialogInfo, script start/finish,
//     CallScript calls whose name contains "leep"/"Bed"),
//   - the game clock at each step.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace
{

FILE *g_pLog = nullptr;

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
    static char s_Buffer[1024];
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

char const *EntityName(eCEntity const *a_pEntity)
{
    if (!a_pEntity)
        return "<null>";
    return Str(a_pEntity->GetName());
}

void LogClock(char const *a_strWhere)
{
    __try
    {
        Entity World = Entity::GetWorldEntity();
        Log("  clock(%s): day %d %02d:%02d", a_strWhere, World.Clock.GetDay(), World.Clock.GetHour(),
            World.Clock.GetMinute());
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("  clock(%s): <exception>", a_strWhere);
    }
}

void DescribeInfoBody(char const *a_strPrefix, gCInfo_PS *a_pInfo)
{
    if (!a_pInfo)
    {
        Log("%s <null>", a_strPrefix);
        return;
    }
    Log("%s info=%p name='%s' owner='%s' parent='%s' folder='%s' condType=%d type=%d permanent=%d sort=%u text='%s'",
        a_strPrefix, a_pInfo, Str(a_pInfo->Name), Str(a_pInfo->Owner), Str(a_pInfo->Parent), Str(a_pInfo->Folder),
        static_cast<GEInt>(a_pInfo->ConditionType.GetValue()), static_cast<GEInt>(a_pInfo->Type.GetValue()),
        static_cast<GEInt>(static_cast<GEBool>(a_pInfo->Permanent)), static_cast<GEU32>(a_pInfo->SortID),
        ToUtf8(a_pInfo->GetDialogDescription()));

    gCInfoScript_PS *pScript = a_pInfo->InfoScript.GetObject();
    if (!pScript)
    {
        Log("%s   script: <none>", a_strPrefix);
        return;
    }
    GEInt iCount = pScript->GetCommandCount();
    for (GEInt i = 0; i < iCount; i++)
    {
        gCInfoScriptLine_PS *pLine = pScript->GetCommand(i);
        if (!pLine)
            continue;
        Log("%s   line %d: cmd='%s' e1='%s' e2='%s' id1='%s' id2='%s'", a_strPrefix, i, Str(pLine->Command),
            Str(pLine->Entity1), Str(pLine->Entity2), Str(pLine->ID1), Str(pLine->ID2));
    }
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

void DescribeSessionBody(gCInfoManager_PS *a_pMgr)
{
    Log("  partner1='%s' partner2='%s' running=%d available=%d", EntityName(a_pMgr->GetDialogPartner1()),
        EntityName(a_pMgr->GetDialogPartner2()), static_cast<GEInt>(static_cast<GEBool>(a_pMgr->IsRunning)),
        a_pMgr->GetAvailableInfoCount());
    GEInt iCount = a_pMgr->GetAvailableInfoCount();
    for (GEInt i = 0; i < iCount && i < 40; i++)
    {
        char strPrefix[32];
        std::snprintf(strPrefix, sizeof(strPrefix), "  [%d]", i);
        DescribeInfo(strPrefix, a_pMgr->GetAvailableInfo(i));
    }
}

void DescribeSession(gCInfoManager_PS *a_pMgr)
{
    __try
    {
        DescribeSessionBody(a_pMgr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("  <exception while describing session>");
    }
}

GEBool IsSleepRelated(GELPCChar a_strName)
{
    if (!a_strName)
        return GEFalse;
    return std::strstr(a_strName, "leep") || std::strstr(a_strName, "Bed") || std::strstr(a_strName, "Rest");
}

// --- gCInfoManager_PS ------------------------------------------------------------------------------------------

mCFunctionHook Hook_StartInfoManager;
GEBool GE_STDCALL StartInfoManager(gCInfoManager_PS *a_pThis, eCEntity &a_Self, eCEntity &a_Other)
{
    Log("StartInfoManager self='%s' other='%s'", EntityName(&a_Self), EntityName(&a_Other));
    LogClock("start");
    GEBool bResult = Hook_StartInfoManager.GetOriginalFunction(&StartInfoManager)(a_pThis, a_Self, a_Other);
    Log("StartInfoManager -> %d", static_cast<GEInt>(bResult));
    return bResult;
}

mCFunctionHook Hook_ShowDialogManager;
void GE_STDCALL ShowDialogManager(gCInfoManager_PS *a_pThis)
{
    Hook_ShowDialogManager.GetOriginalFunction(&ShowDialogManager)(a_pThis);
    Log("ShowDialogManager (menu shown)");
    LogClock("menu");
    DescribeSession(a_pThis);
}

mCFunctionHook Hook_HideDialogManager;
void GE_STDCALL HideDialogManager(gCInfoManager_PS *a_pThis)
{
    Log("HideDialogManager");
    Hook_HideDialogManager.GetOriginalFunction(&HideDialogManager)(a_pThis);
}

mCFunctionHook Hook_ExecuteDialogInfo;
GEBool GE_STDCALL ExecuteDialogInfo(gCInfoManager_PS *a_pThis, gCInfo_PS *a_pInfo)
{
    Log("ExecuteDialogInfo");
    DescribeInfo("  exec:", a_pInfo);
    GEBool bResult = Hook_ExecuteDialogInfo.GetOriginalFunction(&ExecuteDialogInfo)(a_pThis, a_pInfo);
    Log("ExecuteDialogInfo -> %d", static_cast<GEInt>(bResult));
    return bResult;
}

mCFunctionHook Hook_OnInfoScriptStarted;
void GE_STDCALL OnInfoScriptStarted(gCInfoManager_PS *a_pThis, gCInfo_PS const *a_pInfo, bCString const &a_strText)
{
    Log("OnInfoScriptStarted info=%p '%s' str='%s'", a_pInfo, a_pInfo ? Str(a_pInfo->Name) : "", Str(a_strText));
    Hook_OnInfoScriptStarted.GetOriginalFunction(&OnInfoScriptStarted)(a_pThis, a_pInfo, a_strText);
}

mCFunctionHook Hook_OnInfoScriptFinished;
void GE_STDCALL OnInfoScriptFinished(gCInfoManager_PS *a_pThis, gCInfo_PS const *a_pInfo)
{
    Log("OnInfoScriptFinished info=%p '%s'", a_pInfo, a_pInfo ? Str(a_pInfo->Name) : "");
    LogClock("finished");
    Hook_OnInfoScriptFinished.GetOriginalFunction(&OnInfoScriptFinished)(a_pThis, a_pInfo);
}

mCFunctionHook Hook_OnCommandCompleted;
void GE_STDCALL OnCommandCompleted(gCInfoManager_PS *a_pThis, GEBool a_bOk)
{
    Log("OnCommandCompleted ok=%d", static_cast<GEInt>(a_bOk));
    Hook_OnCommandCompleted.GetOriginalFunction(&OnCommandCompleted)(a_pThis, a_bOk);
}

mCFunctionHook Hook_EndInfoManager;
void GE_STDCALL EndInfoManager(gCInfoManager_PS *a_pThis, gCInfo_PS *a_pInfo)
{
    Log("EndInfoManager");
    DescribeInfo("  end:", a_pInfo);
    Hook_EndInfoManager.GetOriginalFunction(&EndInfoManager)(a_pThis, a_pInfo);
}

mCFunctionHook Hook_OnEndInfoManager;
void GE_STDCALL OnEndInfoManager(gCInfoManager_PS *a_pThis)
{
    Log("OnEndInfoManager (dialog closed)");
    LogClock("end");
    Hook_OnEndInfoManager.GetOriginalFunction(&OnEndInfoManager)(a_pThis);
}

// --- gCScriptAdmin ---------------------------------------------------------------------------------------------

mCFunctionHook Hook_CallScript;
GEInt GE_STDCALL CallScript(void *a_pThis, bCString const &a_strName, eCEntity *a_pSelf, eCEntity *a_pOther,
                            GEInt a_iArg)
{
    GELPCChar strName = a_strName.GetText();
    GEBool bLog = IsSleepRelated(strName);
    if (bLog)
    {
        Log("CallScript '%s' self='%s' other='%s' arg=%d", strName, EntityName(a_pSelf), EntityName(a_pOther),
            a_iArg);
        LogClock("before");
    }
    GEInt iResult = Hook_CallScript.GetOriginalFunction(&CallScript)(a_pThis, a_strName, a_pSelf, a_pOther, a_iArg);
    if (bLog)
    {
        Log("CallScript '%s' -> %d", strName, iResult);
        LogClock("after");
    }
    return iResult;
}

mCFunctionHook Hook_CallScriptFromScript;
GEInt GE_STDCALL CallScriptFromScript(void *a_pThis, bCString const &a_strName, GELPVoid a_pSelf, GELPVoid a_pOther,
                                      GEInt a_iArg)
{
    GELPCChar strName = a_strName.GetText();
    GEBool bLog = IsSleepRelated(strName);
    if (bLog)
        Log("CallScriptFromScript '%s' arg=%d", strName, a_iArg);
    GEInt iResult = Hook_CallScriptFromScript.GetOriginalFunction(&CallScriptFromScript)(a_pThis, a_strName, a_pSelf,
                                                                                         a_pOther, a_iArg);
    if (bLog)
        Log("CallScriptFromScript '%s' -> %d", strName, iResult);
    return iResult;
}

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

GELPVoid FindProc(GELPCChar a_strName)
{
    GELPVoid p = PROC_Game(a_strName);
    if (!p)
        p = GetProcAddress("Script.dll", a_strName);
    return p;
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("QuickSleep_debug.log", "a");
    Log("==== Script_QuickSleepDiag loaded (log only, no behaviour change) ====");

#define QS_HOOK(NAME, MANGLED) HookThisCall(Hook_##NAME, FindProc(MANGLED), &NAME, #NAME)
    QS_HOOK(StartInfoManager, "?StartInfoManager@gCInfoManager_PS@@QAE_NAAVeCEntity@@0@Z");
    QS_HOOK(ShowDialogManager, "?ShowDialogManager@gCInfoManager_PS@@IAEXXZ");
    QS_HOOK(HideDialogManager, "?HideDialogManager@gCInfoManager_PS@@IAEXXZ");
    QS_HOOK(ExecuteDialogInfo, "?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z");
    QS_HOOK(OnInfoScriptStarted, "?OnInfoScriptStarted@gCInfoManager_PS@@QAEXPBVgCInfo_PS@@ABVbCString@@@Z");
    QS_HOOK(OnInfoScriptFinished, "?OnInfoScriptFinished@gCInfoManager_PS@@QAEXPBVgCInfo_PS@@@Z");
    QS_HOOK(OnCommandCompleted, "?OnCommandCompleted@gCInfoManager_PS@@QAEX_N@Z");
    QS_HOOK(EndInfoManager, "?EndInfoManager@gCInfoManager_PS@@QAEXPAVgCInfo_PS@@@Z");
    QS_HOOK(OnEndInfoManager, "?OnEndInfoManager@gCInfoManager_PS@@QAEXXZ");
    QS_HOOK(CallScript, "?CallScript@gCScriptAdmin@@UAEHABVbCString@@PAVeCEntity@@1H@Z");
    QS_HOOK(CallScriptFromScript, "?CallScriptFromScript@gCScriptAdmin@@QAEHABVbCString@@PAX1H@Z");
#undef QS_HOOK

    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}

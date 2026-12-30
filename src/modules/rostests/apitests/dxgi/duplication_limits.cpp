/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     How many duplications of a monitor a process and a session can have
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <stdio.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_5.h>

#define PROCESSES 6

typedef HRESULT (WINAPI *CREATE_FACTORY)(REFIID, void **);
typedef HRESULT (WINAPI *CREATE_DEVICE)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT,
                                        ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);

typedef HANDLE (WINAPI *SET_AWARENESS)(HANDLE);

typedef struct _SCREEN
{
    IDXGIOutput5 *Output;
    ID3D11Device *Device;
} SCREEN;

/* The first adapter with a monitor */
static BOOL
OpenScreen(SCREEN *Screen)
{
    CREATE_FACTORY CreateFactory = (CREATE_FACTORY)GetProcAddress(LoadLibraryW(L"dxgi.dll"), "CreateDXGIFactory1");
    CREATE_DEVICE CreateDevice = (CREATE_DEVICE)GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDevice");
    IDXGIFactory1 *Factory = NULL;
    IDXGIAdapter1 *Adapter;
    IDXGIOutput *Output;
    UINT Index;

    ZeroMemory(Screen, sizeof(*Screen));
    if (!CreateFactory || !CreateDevice || FAILED(CreateFactory(IID_IDXGIFactory1, (void **)&Factory)))
        return FALSE;
    for (Index = 0; !Screen->Output && Factory->EnumAdapters1(Index, &Adapter) == S_OK; ++Index)
    {
        if (Adapter->EnumOutputs(0, &Output) == S_OK)
        {
            Output->QueryInterface(IID_IDXGIOutput5, (void **)&Screen->Output);
            CreateDevice(Adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Screen->Device, NULL, NULL);
            Output->Release();
        }
        Adapter->Release();
    }
    Factory->Release();
    return Screen->Output && Screen->Device;
}

static void
CloseScreen(SCREEN *Screen)
{
    if (Screen->Device)
        Screen->Device->Release();
    if (Screen->Output)
        Screen->Output->Release();
}

static HRESULT
Duplicate(SCREEN *Screen, ID3D11Device *Device, BOOL Formats, IDXGIOutputDuplication **Duplication)
{
    static const DXGI_FORMAT Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    SET_AWARENESS SetAwareness = (SET_AWARENESS)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
    static const LONG Refused[] = {-1, -2, -5};
    HANDLE Before = NULL;
    HRESULT Hr;
    ULONG Index;

    *Duplication = (IDXGIOutputDuplication *)(ULONG_PTR)0xdeadbeef;
    if (Formats)
    {
        for (Index = 0; Index < _countof(Refused); ++Index)
        {
            Before = SetAwareness(LongToHandle(Refused[Index]));
            Hr = Screen->Output->DuplicateOutput1(Device, 0, 1, &Format, Duplication);
            ok(Hr == DXGI_ERROR_UNSUPPORTED, "With the awareness %ld: %#lx\n", Refused[Index], Hr);
            ok(*Duplication == NULL, "With the awareness %ld: %p\n", Refused[Index], *Duplication);
            SetAwareness(Before);
        }
        SetAwareness(LongToHandle(-4));
        Hr = Screen->Output->DuplicateOutput1(Device, 0, 1, &Format, Duplication);
        SetAwareness(Before);
        return Hr;
    }
    return Screen->Output->DuplicateOutput(Device, Duplication);
}

static void
CheckProcess(void)
{
    IDXGIOutputDuplication *First, *Second;
    SCREEN Screen, Other;
    HRESULT Hr;
    int Case;

    if (!OpenScreen(&Screen) || !OpenScreen(&Other))
    {
        skip("No monitor or no device\n");
        return;
    }
    Hr = Duplicate(&Screen, Screen.Device, FALSE, &First);
    ok(Hr == S_OK, "The first duplication: %#lx\n", Hr);
    if (FAILED(Hr))
        return;
    for (Case = 0; Case < 8; ++Case)
    {
        Hr = Duplicate(Case & 1 ? &Other : &Screen, Case & 2 ? Other.Device : Screen.Device, Case & 4, &Second);
        ok(Hr == E_INVALIDARG, "Case %d, a second duplication: %#lx\n", Case, Hr);
        ok(Second == NULL, "Case %d, a second duplication: %p\n", Case, Second);
        if (Hr == S_OK)
            Second->Release();
    }
    First->Release();
    for (Case = 0; Case < 8; ++Case)
    {
        Hr = Duplicate(Case & 1 ? &Other : &Screen, Case & 2 ? Other.Device : Screen.Device, Case & 4, &Second);
        ok(Hr == S_OK, "Case %d, after the release: %#lx\n", Case, Hr);
        if (Hr == S_OK)
            Second->Release();
    }
    CloseScreen(&Other);
    CloseScreen(&Screen);
}

static void
RunChild(char **Args)
{
    HANDLE Ready = UlongToHandle(strtoul(Args[3], NULL, 16)), End = UlongToHandle(strtoul(Args[4], NULL, 16));
    IDXGIOutputDuplication *Duplication = NULL;
    HRESULT Hr = E_FAIL;
    SCREEN Screen;

    if (OpenScreen(&Screen))
        Hr = Duplicate(&Screen, Screen.Device, FALSE, &Duplication);
    SetEvent(Ready);
    WaitForSingleObject(End, INFINITE);
    ExitProcess(Hr);
}

/* Each process keeps its duplication until all have asked for one */
static void
CheckSession(void)
{
    SECURITY_ATTRIBUTES Inherit = {sizeof(Inherit), NULL, TRUE};
    HANDLE End = CreateEventW(&Inherit, TRUE, FALSE, NULL), Processes[PROCESSES] = {}, Ready[2];
    STARTUPINFOA Startup = {sizeof(Startup)};
    PROCESS_INFORMATION Info;
    char Command[MAX_PATH + 64], **Args;
    DWORD Index, Code;

    winetest_get_mainargs(&Args);
    for (Index = 0; Index < PROCESSES; ++Index)
    {
        Ready[0] = CreateEventW(&Inherit, TRUE, FALSE, NULL);
        sprintf(Command, "\"%s\" duplication_limits child %lx %lx", Args[0], HandleToUlong(Ready[0]), HandleToUlong(End));
        if (CreateProcessA(NULL, Command, NULL, NULL, TRUE, 0, NULL, NULL, &Startup, &Info))
        {
            Processes[Index] = Ready[1] = Info.hProcess;
            CloseHandle(Info.hThread);
            WaitForMultipleObjects(2, Ready, FALSE, INFINITE);
        }
        CloseHandle(Ready[0]);
    }
    SetEvent(End);
    for (Index = 0; Index < PROCESSES; ++Index)
    {
        ok(Processes[Index] != NULL, "Process %lu did not start\n", Index);
        if (!Processes[Index])
            continue;
        WaitForSingleObject(Processes[Index], INFINITE);
        ok(GetExitCodeProcess(Processes[Index], &Code), "Process %lu has no result\n", Index);
        ok(Code == (DWORD)(Index < 4 ? S_OK : DXGI_ERROR_NOT_CURRENTLY_AVAILABLE), "Process %lu: %#lx\n", Index, Code);
        CloseHandle(Processes[Index]);
    }
    CloseHandle(End);
}

START_TEST(duplication_limits)
{
    char **Args;

    if (winetest_get_mainargs(&Args) == 5)
        RunChild(Args);
    CheckProcess();
    CheckSession();
    /* The processes that ended hold no duplication */
    CheckProcess();
}

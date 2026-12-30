/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests for screen reads, presentation and the pointer when another desktop, such as the secure one, is shown
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dwmapi.h>
#include <d3dkmthk.h>

#define SHOWN  RGB(0, 0, 255)
#define SECRET RGB(0, 255, 0)

typedef struct
{
    HDESK Desktop;
    HANDLE Go, Done;
    BOOL Quit;
    BOOL Shown;
} OTHER_THREAD;

static LONG Switches, OtherSwitches;
static int Activations, Deactivations;
static IDXGIOutput1 *Output;
static ID3D11Device *Device;
static D3DKMT_HANDLE KmtAdapter, KmtDevice;
static D3DDDI_VIDEO_PRESENT_SOURCE_ID KmtSource;

static void CALLBACK
SwitchProc(HWINEVENTHOOK Hook, DWORD Event, HWND Window, LONG Object, LONG Child, DWORD Thread, DWORD Time)
{
    ++Switches;
}

static void CALLBACK
OtherSwitchProc(HWINEVENTHOOK Hook, DWORD Event, HWND Window, LONG Object, LONG Child, DWORD Thread, DWORD Time)
{
    ++OtherSwitches;
}

static HWINEVENTHOOK
HookSwitches(WINEVENTPROC Proc)
{
    return SetWinEventHook(EVENT_SYSTEM_DESKTOPSWITCH, EVENT_SYSTEM_DESKTOPSWITCH, NULL, Proc, 0, 0, WINEVENT_OUTOFCONTEXT);
}

static LRESULT CALLBACK
GameProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_ACTIVATEAPP)
        ++*(wParam ? &Activations : &Deactivations);
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static void
WaitFor(const volatile int *Count, int Value)
{
    MSG Message;

    while (*Count < Value)
    {
        WaitMessage();
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
    }
}

static NTSTATUS
Own(BOOL Take)
{
    const D3DKMT_VIDPNSOURCEOWNER_TYPE Type = D3DKMT_VIDPNSOURCEOWNER_EXCLUSIVE;
    D3DKMT_SETVIDPNSOURCEOWNER Args = {KmtDevice, &Type, &KmtSource, 1};

    if (!Take)
        Args.VidPnSourceCount = 0;
    return D3DKMTSetVidPnSourceOwner(&Args);
}

static NTSTATUS
QueryOwner(void)
{
    const D3DKMT_CHECKVIDPNEXCLUSIVEOWNERSHIP Args = {KmtAdapter, KmtSource};

    return D3DKMTCheckVidPnExclusiveOwnership(&Args);
}

static void
CheckOwner(const char *Name, BOOL Shown)
{
    NTSTATUS Status;

    if (KmtDevice == 0)
        return;
    Status = QueryOwner();
    ok(Status == (Shown ? STATUS_SUCCESS : STATUS_GRAPHICS_PRESENT_OCCLUDED), "%s: the owner is %#lx\n", Name, Status);
    Status = Own(TRUE);
    ok(Status == (Shown ? STATUS_SUCCESS : STATUS_ACCESS_DENIED), "%s: taking the display gave %#lx\n", Name, Status);
    Status = QueryOwner();
    ok(Status == STATUS_GRAPHICS_PRESENT_OCCLUDED, "%s: the new owner is %#lx\n", Name, Status);
    Status = Own(FALSE);
    ok(Status == STATUS_SUCCESS, "%s: giving the display back gave %#lx\n", Name, Status);
}

static void
CheckInput(const char *Name, HDESK Desktop, BOOL Shown)
{
    BOOL Input = 2, Ret;
    DWORD Needed = 0;

    Ret = GetUserObjectInformationW(Desktop, UOI_IO, &Input, sizeof(Input), &Needed);
    ok(Ret && Input == Shown && Needed == sizeof(Input), "%s: UOI_IO gave %d, %d, %lu\n", Name, Ret, Input, Needed);
}

static HWND
CreateColored(LPCWSTR Class, COLORREF Color, LONG x)
{
    WNDCLASSW WndClass = {0};
    HWND Window;

    WndClass.lpfnWndProc = DefWindowProcW;
    WndClass.hInstance = GetModuleHandleW(NULL);
    WndClass.lpszClassName = Class;
    WndClass.hbrBackground = CreateSolidBrush(Color);
    RegisterClassW(&WndClass);
    Window = CreateWindowExW(WS_EX_TOPMOST, Class, L"", WS_POPUP | WS_VISIBLE, x, 0, 200, 200, NULL,
                             NULL, NULL, NULL);
    UpdateWindow(Window);
    return Window;
}

static void
Settle(void)
{
    MSG Message;
    int i;

    for (i = 0; i < 4; ++i)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        DwmFlush();
    }
}

/* Color: CLR_INVALID when the screen must not be readable */
static void
CheckScreen(const char *Name, COLORREF Color)
{
    HDC Screen = GetDC(NULL), Memory = CreateCompatibleDC(Screen);
    HBITMAP Bitmap = CreateBitmap(16, 16, 1, 32, NULL);
    HGDIOBJ Old = SelectObject(Memory, Bitmap);
    BOOL Readable = Color != CLR_INVALID, Ret;

    ok(Screen != NULL, "%s: no screen DC\n", Name);
    PatBlt(Memory, 0, 0, 16, 16, WHITENESS);
    SetLastError(0xdeadbeef);
    Ret = BitBlt(Memory, 0, 0, 16, 16, Screen, 20, 20, SRCCOPY);
    ok(Ret == Readable, "%s: BitBlt gave %d\n", Name, Ret);
    if (!Readable)
        ok(GetLastError() == ERROR_INVALID_HANDLE, "%s: BitBlt error %lu\n", Name, GetLastError());
    ok(GetPixel(Memory, 4, 4) == (Readable ? Color : RGB(255, 255, 255)), "%s: BitBlt read %06lx\n", Name,
       GetPixel(Memory, 4, 4));
    Ret = StretchBlt(Memory, 0, 0, 8, 8, Screen, 20, 20, 16, 16, SRCCOPY);
    ok(Ret == Readable, "%s: StretchBlt gave %d\n", Name, Ret);
    ok(GetPixel(Memory, 4, 4) == (Readable ? Color : RGB(255, 255, 255)), "%s: StretchBlt read %06lx\n", Name,
       GetPixel(Memory, 4, 4));
    ok(GetPixel(Screen, 30, 30) == Color, "%s: GetPixel read %06lx\n", Name, GetPixel(Screen, 30, 30));
    SelectObject(Memory, Old);
    DeleteObject(Bitmap);
    DeleteDC(Memory);
    ReleaseDC(NULL, Screen);
}

static DWORD WINAPI
OtherThread(void *Parameter)
{
    OTHER_THREAD *Other = (OTHER_THREAD *)Parameter;
    HWND Window;

    ok(SetThreadDesktop(Other->Desktop), "SetThreadDesktop: %lu\n", GetLastError());
    Window = CreateColored(L"DesktopSwitchOther", SECRET, 0);
    ok(Window != NULL, "no window on the other desktop: %lu\n", GetLastError());
    ok(HookSwitches(OtherSwitchProc) != NULL, "no hook on the other desktop: %lu\n", GetLastError());
    SetEvent(Other->Done);
    for (;;)
    {
        while (MsgWaitForMultipleObjects(1, &Other->Go, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0)
        {
            MSG Message;

            while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
                DispatchMessageW(&Message);
        }
        if (Other->Quit)
            break;
        Settle();
        CheckScreen(Other->Shown ? "shown other desktop" : "hidden other desktop", Other->Shown ? SECRET : CLR_INVALID);
        CheckOwner(Other->Shown ? "shown other desktop" : "hidden other desktop", Other->Shown);
        SetEvent(Other->Done);
    }
    DestroyWindow(Window);
    return 0;
}

static void
Ask(OTHER_THREAD *Other, BOOL Shown)
{
    Other->Shown = Shown;
    SetEvent(Other->Go);
    WaitForSingleObject(Other->Done, INFINITE);
}

static void
CheckState(const char *Name, IDXGISwapChain1 *Chain, HWND Window, BOOL Shown)
{
    HRESULT Status = Shown ? S_OK : DXGI_STATUS_OCCLUDED, Hr;
    DWM_TIMING_INFO Timing = {sizeof(Timing)};
    POINT Point = {-1, -1};
    BOOL Enabled = FALSE, Ret;
    int i;

    Settle();
    CheckInput(Name, GetThreadDesktop(GetCurrentThreadId()), Shown);
    CheckOwner(Name, Shown);
    CheckScreen(Name, Shown ? SHOWN : CLR_INVALID);
    Hr = Chain->Present(0, DXGI_PRESENT_TEST);
    ok(Hr == Status, "%s: test present %#lx\n", Name, Hr);
    for (i = 0; i < 6; ++i)
    {
        Hr = Chain->Present(1, 0);
        ok(Hr == Status, "%s: present %d gave %#lx\n", Name, i, Hr);
    }
    Hr = Chain->Present(0, 0);
    ok(Hr == Status, "%s: present without interval %#lx\n", Name, Hr);
    ok(DwmFlush() == S_OK, "%s: DwmFlush\n", Name);
    ok(DwmGetCompositionTimingInfo(NULL, &Timing) == S_OK, "%s: timing\n", Name);
    ok(DwmIsCompositionEnabled(&Enabled) == S_OK && Enabled, "%s: composition is %d\n", Name, Enabled);
    ok(IsWindowVisible(Window), "%s: the window is hidden\n", Name);

    SetLastError(0xdeadbeef);
    Ret = GetCursorPos(&Point);
    ok(Ret == Shown, "%s: GetCursorPos gave %d\n", Name, Ret);
    if (!Shown)
        ok(GetLastError() == ERROR_ACCESS_DENIED, "%s: GetCursorPos error %lu\n", Name, GetLastError());
    Ret = SetCursorPos(500, 300);
    ok(Ret == Shown, "%s: SetCursorPos gave %d\n", Name, Ret);
    ok((GetForegroundWindow() != NULL) == Shown, "%s: another foreground window\n", Name);
}

/* A game in exclusive full screen: the state outlives the switch, whether or not the game presents meanwhile */
static void
TestFullScreen(IDXGIFactory2 *Factory, HDESK Desktop, HDESK Other)
{
    DXGI_SWAP_CHAIN_DESC1 Desc = {0};
    DXGI_OUTPUT_DESC OutputDesc;
    WNDCLASSW WndClass = {0};
    IDXGISwapChain1 *Chain = NULL;
    BOOL State, Presents;
    RECT Rect;
    HRESULT Hr;
    HWND Window;
    int i;

    if (Output == NULL || FAILED(Output->GetDesc(&OutputDesc)))
    {
        skip("no output\n");
        return;
    }
    WndClass.lpfnWndProc = GameProc;
    WndClass.lpszClassName = L"DesktopSwitchGame";
    RegisterClassW(&WndClass);
    Window = CreateWindowExW(0, WndClass.lpszClassName, L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 640, 480, NULL, NULL,
                             NULL, NULL);
    SetForegroundWindow(Window);
    Desc.Width = OutputDesc.DesktopCoordinates.right - OutputDesc.DesktopCoordinates.left;
    Desc.Height = OutputDesc.DesktopCoordinates.bottom - OutputDesc.DesktopCoordinates.top;
    Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    Desc.SampleDesc.Count = 1;
    Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    Desc.BufferCount = 2;
    Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    Hr = Factory->CreateSwapChainForHwnd(Device, Window, &Desc, NULL, NULL, &Chain);
    ok(Hr == S_OK, "game: CreateSwapChainForHwnd: %#lx\n", Hr);
    if (Hr != S_OK)
        return;
    Hr = Chain->SetFullscreenState(TRUE, NULL);
    ok(Hr == S_OK, "game: SetFullscreenState: %#lx\n", Hr);
    Settle();
    Hr = Chain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);
    ok(Hr == S_OK, "game: ResizeBuffers: %#lx\n", Hr);
    for (Presents = FALSE; Presents <= TRUE; ++Presents)
    {
        for (i = 0; i < 4; ++i)
        {
            Hr = Chain->Present(1, 0);
            ok(Hr == S_OK, "game %d: present %#lx\n", Presents, Hr);
        }
        Activations = Deactivations = 0;
        ok(SwitchDesktop(Other), "game %d: SwitchDesktop: %lu\n", Presents, GetLastError());
        WaitFor(&Deactivations, 1);
        ok(Activations == 0, "game %d: activated %d times\n", Presents, Activations);
        for (i = 0; Presents && i < 6; ++i)
        {
            Hr = Chain->Present(1, 0);
            ok(Hr == DXGI_STATUS_OCCLUDED, "game: hidden present %#lx\n", Hr);
        }
        State = FALSE;
        Hr = Chain->GetFullscreenState(&State, NULL);
        ok(Hr == S_OK && State, "game %d: hidden state %#lx, %d\n", Presents, Hr, State);
        if (Presents)
        {
            Hr = Chain->SetFullscreenState(TRUE, NULL);
            ok(Hr == S_OK, "game: hidden SetFullscreenState: %#lx\n", Hr);
        }
        ok(SwitchDesktop(Desktop), "game %d: SwitchDesktop back: %lu\n", Presents, GetLastError());
        WaitFor(&Activations, 1);
        ok(Deactivations == 1, "game %d: deactivated %d times\n", Presents, Deactivations);
        ok(GetForegroundWindow() == Window, "game %d: another foreground window\n", Presents);
        State = FALSE;
        Hr = Chain->GetFullscreenState(&State, NULL);
        ok(Hr == S_OK && State, "game %d: state %#lx, %d\n", Presents, Hr, State);
        GetWindowRect(Window, &Rect);
        ok(EqualRect(&Rect, &OutputDesc.DesktopCoordinates) && !IsIconic(Window), "game %d: window at %ld,%ld,%ld,%ld\n",
           Presents, Rect.left, Rect.top, Rect.right, Rect.bottom);
        /* The first frame may still find the display taken away */
        Hr = Chain->Present(1, 0);
        ok(Hr == S_OK || Hr == DXGI_STATUS_OCCLUDED, "game %d: first present %#lx\n", Presents, Hr);
        Hr = Chain->Present(1, 0);
        ok(Hr == S_OK, "game %d: second present %#lx\n", Presents, Hr);
    }
    Hr = Chain->SetFullscreenState(FALSE, NULL);
    ok(Hr == S_OK, "game: leaving full screen: %#lx\n", Hr);
    Chain->Release();
    DestroyWindow(Window);
}

/* Which picture a program gets when it asks for copies of the screen */
static IDXGIOutputDuplication *
Duplicate(const char *Name, HRESULT Expected)
{
    IDXGIOutputDuplication *Duplication = NULL;
    HRESULT Hr;

    if (Output == NULL)
        return NULL;
    Hr = Output->DuplicateOutput(Device, &Duplication);
    ok(Hr == Expected, "%s: DuplicateOutput: %#lx\n", Name, Hr);
    return Duplication;
}

START_TEST(desktop_switch)
{
    HDESK Desktop = GetThreadDesktop(GetCurrentThreadId());
    OTHER_THREAD Other = {0};
    HWND Window, Target;
    IDXGIDevice *DxgiDevice = NULL;
    IDXGIAdapter *Adapter = NULL, *First = NULL;
    IDXGIOutput *AdapterOutput = NULL;
    IDXGIOutputDuplication *Duplication;
    D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME Open = {{0}};
    D3DKMT_CREATEDEVICE Create = {{0}};
    D3DKMT_CLOSEADAPTER Close;
    D3DKMT_DESTROYDEVICE Destroy;
    DXGI_OUTDUPL_FRAME_INFO FrameInfo;
    IDXGIResource *Frame = NULL;
    HWINEVENTHOOK Hook;
    IDXGIFactory2 *Factory = NULL;
    IDXGISwapChain1 *Chain = NULL;
    DXGI_SWAP_CHAIN_DESC1 Desc = {0};
    HANDLE Thread, Occlusion;
    DWORD Cookie = 0;
    HRESULT Hr;

    SetProcessDPIAware();
    Other.Desktop = CreateDesktopW(L"LntDesktopSwitch", NULL, NULL, 0, GENERIC_ALL, NULL);
    if (Other.Desktop == NULL)
    {
        skip("no second desktop: %lu\n", GetLastError());
        return;
    }
    Window = CreateColored(L"DesktopSwitchShown", SHOWN, 0);
    Target = CreateColored(L"DesktopSwitchChain", 0, 300);
    SetForegroundWindow(Window);

    Hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                           D3D11_SDK_VERSION, &Device, NULL, NULL);
    if (FAILED(Hr))
        Hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                               D3D11_SDK_VERSION, &Device, NULL, NULL);
    ok(Hr == S_OK, "D3D11CreateDevice: %#lx\n", Hr);
    if (Hr != S_OK)
        return;
    Device->QueryInterface(IID_IDXGIDevice, (void **)&DxgiDevice);
    DxgiDevice->GetAdapter(&Adapter);
    Adapter->GetParent(IID_IDXGIFactory2, (void **)&Factory);
    /* The software renderer has no output of its own */
    if (FAILED(Adapter->EnumOutputs(0, &AdapterOutput)) && SUCCEEDED(Factory->EnumAdapters(0, &First)))
    {
        First->EnumOutputs(0, &AdapterOutput);
        First->Release();
    }
    if (AdapterOutput != NULL)
    {
        AdapterOutput->QueryInterface(IID_IDXGIOutput1, (void **)&Output);
        AdapterOutput->Release();
    }
    lstrcpyW(Open.DeviceName, L"\\\\.\\DISPLAY1");
    if (D3DKMTOpenAdapterFromGdiDisplayName(&Open) == STATUS_SUCCESS)
    {
        Create.hAdapter = KmtAdapter = Open.hAdapter;
        KmtSource = Open.VidPnSourceId;
        if (D3DKMTCreateDevice(&Create) == STATUS_SUCCESS)
            KmtDevice = Create.hDevice;
    }
    if (KmtDevice == 0)
        skip("no display device\n");
    Desc.Width = Desc.Height = 200;
    Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    Desc.SampleDesc.Count = 1;
    Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    Desc.BufferCount = 2;
    Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    Hr = Factory->CreateSwapChainForHwnd(Device, Target, &Desc, NULL, NULL, &Chain);
    ok(Hr == S_OK, "CreateSwapChainForHwnd: %#lx\n", Hr);
    if (Hr != S_OK)
        return;
    Occlusion = CreateEventW(NULL, FALSE, FALSE, NULL);
    ok(Factory->RegisterOcclusionStatusEvent(Occlusion, &Cookie) == S_OK, "no occlusion event\n");

    Other.Go = CreateEventW(NULL, FALSE, FALSE, NULL);
    Other.Done = CreateEventW(NULL, FALSE, FALSE, NULL);
    Thread = CreateThread(NULL, 0, OtherThread, &Other, 0, NULL);
    WaitForSingleObject(Other.Done, INFINITE);

    Hook = HookSwitches(SwitchProc);
    ok(Hook != NULL, "no hook: %lu\n", GetLastError());

    CheckState("before", Chain, Window, TRUE);
    CheckInput("the other desktop", Other.Desktop, FALSE);
    Ask(&Other, FALSE);
    WaitForSingleObject(Occlusion, 0);
    Duplication = Duplicate("before", S_OK);
    if (KmtDevice != 0)
        ok(Own(TRUE) == STATUS_SUCCESS, "cannot own the display\n");

    ok(SwitchDesktop(Other.Desktop), "SwitchDesktop: %lu\n", GetLastError());
    ok(WaitForSingleObject(Occlusion, 5000) == WAIT_OBJECT_0, "no occlusion event for the hidden desktop\n");
    if (Duplication != NULL)
    {
        Hr = Duplication->AcquireNextFrame(0, &FrameInfo, &Frame);
        ok(Hr == DXGI_ERROR_ACCESS_LOST, "hidden: AcquireNextFrame: %#lx\n", Hr);
        Duplication->Release();
    }
    Ask(&Other, TRUE);
    CheckInput("the other desktop", Other.Desktop, TRUE);
    CheckState("hidden", Chain, Window, FALSE);
    ok(Switches == 1 && OtherSwitches == 1, "%ld and %ld switches\n", Switches, OtherSwitches);
    Duplicate("hidden", E_ACCESSDENIED);

    ok(SwitchDesktop(Desktop), "SwitchDesktop back: %lu\n", GetLastError());
    ok(WaitForSingleObject(Occlusion, 5000) == WAIT_OBJECT_0, "no occlusion event for the shown desktop\n");
    Ask(&Other, FALSE);
    CheckState("after", Chain, Window, TRUE);
    ok(Switches == 2 && OtherSwitches == 2, "%ld and %ld switches\n", Switches, OtherSwitches);
    Duplication = Duplicate("after", S_OK);
    if (Duplication != NULL)
        Duplication->Release();
    TestFullScreen(Factory, Desktop, Other.Desktop);
    UnhookWinEvent(Hook);

    Other.Quit = TRUE;
    SetEvent(Other.Go);
    WaitForSingleObject(Thread, INFINITE);
    CloseHandle(Thread);
    ok(CloseDesktop(Other.Desktop), "CloseDesktop: %lu\n", GetLastError());
    if (KmtDevice != 0)
    {
        Destroy.hDevice = KmtDevice;
        D3DKMTDestroyDevice(&Destroy);
    }
    if (KmtAdapter != 0)
    {
        Close.hAdapter = KmtAdapter;
        D3DKMTCloseAdapter(&Close);
    }
    if (Output != NULL)
        Output->Release();
    Factory->UnregisterOcclusionStatus(Cookie);
    Chain->Release();
    Factory->Release();
    Adapter->Release();
    DxgiDevice->Release();
    Device->Release();
    DestroyWindow(Target);
    DestroyWindow(Window);
}

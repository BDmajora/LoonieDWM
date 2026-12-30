/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Textures, fences and composition surfaces shared with a sandboxed process
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <stdio.h>
#include <initguid.h>
#include <d3d11_4.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <sddl.h>
#include <aclapi.h>

typedef HRESULT (WINAPI *CREATE_DEVICE)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *,
                                        UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);
typedef HRESULT (WINAPI *CREATE_DEVICE3)(IUnknown *, REFIID, void **);
typedef HRESULT (WINAPI *CREATE_SURFACE_HANDLE)(DWORD, SECURITY_ATTRIBUTES *, HANDLE *);
typedef HRESULT (WINAPI *CREATE_FACTORY2)(UINT, REFIID, void **);
typedef HRESULT (WINAPI *CREATE_CONTAINER)(PCWSTR, PCWSTR, PCWSTR, void *, DWORD, PSID *);
typedef HRESULT (WINAPI *DELETE_CONTAINER)(PCWSTR);

#define COLOR 0xff20c080u
#define SHARED_NAME L"LiberNTSandboxShared"

enum
{
    STEP_CONTAINER,
    STEP_INTEGRITY,
    STEP_DEVICE,
    STEP_OPEN_PARENT,
    STEP_TEXTURE,
    STEP_PIXEL,
    STEP_READ_ONLY,
    STEP_BY_NAME,
    STEP_GLOBAL,
    STEP_KEYED,
    STEP_KEYED_ACQUIRE,
    STEP_FENCE,
    STEP_FENCE_SIGNAL,
    STEP_SURFACE_CHAIN,
    STEP_SURFACE_PRESENT,
    STEP_COMP_DEVICE,
    STEP_COMP_COMMIT,
    STEP_COMP_HANDLE,
    STEP_COMP_TARGET,
    STEP_COMP_SURFACE_FROM_HANDLE,
    STEP_DWM_FLUSH,
    STEP_DWM_GET,
    STEP_DWM_SET,
    STEP_SET_PROP,
    STEP_REMOVE_PROP,
    STEP_GET_PROP,
    STEP_COUNT
};

static const char *const StepNames[STEP_COUNT] =
{
    "app container", "integrity", "device", "open parent", "texture", "pixel", "read-only texture", "by name", "global handle", "keyed mutex texture",
    "keyed mutex acquire", "fence", "fence signal", "swap chain on the surface", "present to the surface", "composition device",
    "composition commit", "composition handle", "target on the parent's window", "surface from handle", "flush",
    "get window attribute", "set window attribute", "set property", "remove property", "get property"
};

typedef struct
{
    ULONGLONG Texture, ReadOnly, Global, Keyed, Fence, Surface, Window;
    ULONG Parent;
    ULONG Result[STEP_COUNT];
} EXCHANGE;

template <class T> static void
Drop(T *&Object)
{
    if (Object)
        Object->Release();
    Object = NULL;
}

static ID3D11Device5 *
CreateDevice(ID3D11DeviceContext4 **Context, HRESULT *Result)
{
    CREATE_DEVICE Create = (CREATE_DEVICE)GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDevice");
    ID3D11Device *Device = NULL;
    ID3D11DeviceContext *First = NULL;
    ID3D11Device5 *Device5 = NULL;

    *Result = Create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &Device, NULL,
                     &First);
    if (FAILED(*Result))
        *Result = Create(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &Device, NULL,
                         &First);
    if (Device)
    {
        Device->QueryInterface(IID_ID3D11Device5, (void **)&Device5);
        First->QueryInterface(IID_ID3D11DeviceContext4, (void **)Context);
        First->Release();
        Device->Release();
    }
    return Device5;
}

static DWORD
ReadPixel(ID3D11Device *Device, ID3D11DeviceContext *Context, ID3D11Texture2D *Texture)
{
    D3D11_TEXTURE2D_DESC Desc;
    D3D11_MAPPED_SUBRESOURCE Map;
    ID3D11Texture2D *Copy = NULL;
    DWORD Color = 0;

    Texture->GetDesc(&Desc);
    Desc.Usage = D3D11_USAGE_STAGING;
    Desc.BindFlags = Desc.MiscFlags = 0;
    Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(Device->CreateTexture2D(&Desc, NULL, &Copy)))
        return 0;
    Context->CopyResource(Copy, Texture);
    if (SUCCEEDED(Context->Map(Copy, 0, D3D11_MAP_READ, 0, &Map)))
    {
        Color = *(DWORD *)Map.pData;
        Context->Unmap(Copy, 0);
    }
    Copy->Release();
    return Color;
}

static void
RunChild(EXCHANGE *Exchange)
{
    ULONG *Result = Exchange->Result;
    HRESULT Hr;
    ID3D11DeviceContext4 *Context = NULL;
    ID3D11Device5 *Device = CreateDevice(&Context, &Hr);
    ID3D11Texture2D *Texture = NULL;
    IDXGIKeyedMutex *Mutex = NULL;
    ID3D11Fence *Fence = NULL;
    IDXGIFactory2 *Factory = NULL;
    IDXGIFactoryMedia *Media = NULL;
    IDXGISwapChain1 *Chain = NULL;
    IDXGIDevice *Dxgi = NULL;
    IDCompositionDesktopDevice *Comp = NULL;
    IDCompositionTarget *Target = NULL;
    IDCompositionDevice *Comp1 = NULL;
    IUnknown *Surface = NULL;
    HMODULE DcompModule = LoadLibraryW(L"dcomp.dll"), DwmModule = LoadLibraryW(L"dwmapi.dll");
    HWND Window = (HWND)(ULONG_PTR)Exchange->Window;
    HANDLE Handle;
    RECT Bounds;
    BOOL Value = TRUE;
    BYTE Label[128];
    DWORD Size;

    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &Handle);
    GetTokenInformation(Handle, TokenIsAppContainer, &Result[STEP_CONTAINER], sizeof(ULONG), &Size);
    GetTokenInformation(Handle, TokenIntegrityLevel, Label, sizeof(Label), &Size);
    Result[STEP_INTEGRITY] = *GetSidSubAuthority(((TOKEN_MANDATORY_LABEL *)Label)->Label.Sid, 0) <= SECURITY_MANDATORY_LOW_RID;
    CloseHandle(Handle);
    Result[STEP_DEVICE] = Device ? S_OK : Hr;
    Handle = OpenProcess(PROCESS_DUP_HANDLE, FALSE, Exchange->Parent);
    Result[STEP_OPEN_PARENT] = Handle ? 0 : GetLastError();
    if (!Device || !Context)
        return;
    Result[STEP_TEXTURE] = Device->OpenSharedResource1((HANDLE)(ULONG_PTR)Exchange->Texture, IID_ID3D11Texture2D, (void **)&Texture);
    if (Texture)
        Result[STEP_PIXEL] = ReadPixel(Device, Context, Texture);
    Drop(Texture);
    Result[STEP_READ_ONLY] = Device->OpenSharedResource1((HANDLE)(ULONG_PTR)Exchange->ReadOnly, IID_ID3D11Texture2D, (void **)&Texture);
    Drop(Texture);
    Result[STEP_BY_NAME] = Device->OpenSharedResourceByName(SHARED_NAME, DXGI_SHARED_RESOURCE_READ, IID_ID3D11Texture2D, (void **)&Texture);
    Drop(Texture);
    Result[STEP_GLOBAL] = Device->OpenSharedResource((HANDLE)(ULONG_PTR)Exchange->Global, IID_ID3D11Texture2D, (void **)&Texture);
    Drop(Texture);
    Result[STEP_KEYED] = Device->OpenSharedResource1((HANDLE)(ULONG_PTR)Exchange->Keyed, IID_ID3D11Texture2D, (void **)&Texture);
    if (Texture && SUCCEEDED(Texture->QueryInterface(IID_IDXGIKeyedMutex, (void **)&Mutex)))
    {
        Result[STEP_KEYED_ACQUIRE] = Mutex->AcquireSync(1, INFINITE);
        Mutex->ReleaseSync(2);
    }
    Drop(Mutex);
    Drop(Texture);
    Result[STEP_FENCE] = Device->OpenSharedFence((HANDLE)(ULONG_PTR)Exchange->Fence, IID_ID3D11Fence, (void **)&Fence);
    if (Fence)
    {
        Result[STEP_FENCE_SIGNAL] = Context->Signal(Fence, 7);
        Context->Flush();
    }

    Device->QueryInterface(IID_IDXGIDevice, (void **)&Dxgi);
    ((CREATE_FACTORY2)GetProcAddress(LoadLibraryW(L"dxgi.dll"), "CreateDXGIFactory2"))(0, IID_IDXGIFactory2, (void **)&Factory);
    if (Factory)
        Factory->QueryInterface(IID_IDXGIFactoryMedia, (void **)&Media);
    if (Media)
    {
        DXGI_SWAP_CHAIN_DESC1 Desc = {64, 64, DXGI_FORMAT_B8G8R8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2,
                                      DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, DXGI_ALPHA_MODE_PREMULTIPLIED, 0};

        Result[STEP_SURFACE_CHAIN] = Media->CreateSwapChainForCompositionSurfaceHandle(Device, (HANDLE)(ULONG_PTR)Exchange->Surface,
                                                                                       &Desc, NULL, &Chain);
        if (Chain)
            Result[STEP_SURFACE_PRESENT] = Chain->Present(0, 0);
    }
    Result[STEP_COMP_DEVICE] = ((CREATE_DEVICE3)GetProcAddress(DcompModule, "DCompositionCreateDevice3"))(Dxgi,
            IID_IDCompositionDesktopDevice, (void **)&Comp);
    if (Comp)
    {
        Result[STEP_COMP_COMMIT] = Comp->Commit();
        Result[STEP_COMP_TARGET] = Comp->CreateTargetForHwnd(Window, TRUE, &Target);
        Result[STEP_COMP_SURFACE_FROM_HANDLE] = Comp->CreateSurfaceFromHandle((HANDLE)(ULONG_PTR)Exchange->Surface, &Surface);
    }
    Result[STEP_COMP_HANDLE] = ((CREATE_SURFACE_HANDLE)GetProcAddress(DcompModule, "DCompositionCreateSurfaceHandle"))(
            COMPOSITIONOBJECT_ALL_ACCESS, NULL, &Handle);
    Result[STEP_DWM_FLUSH] = ((HRESULT (WINAPI *)(void))GetProcAddress(DwmModule, "DwmFlush"))();
    Result[STEP_DWM_GET] = ((HRESULT (WINAPI *)(HWND, DWORD, void *, DWORD))GetProcAddress(DwmModule, "DwmGetWindowAttribute"))(
            Window, DWMWA_EXTENDED_FRAME_BOUNDS, &Bounds, sizeof(Bounds));
    Result[STEP_DWM_SET] = ((HRESULT (WINAPI *)(HWND, DWORD, const void *, DWORD))GetProcAddress(DwmModule, "DwmSetWindowAttribute"))(
            Window, DWMWA_TRANSITIONS_FORCEDISABLED, &Value, sizeof(Value));
    SetLastError(0);
    SetPropW(Window, L"SandboxOther", (HANDLE)1);
    Result[STEP_SET_PROP] = GetLastError();
    SetLastError(0);
    RemovePropW(Window, L"SandboxOwn");
    Result[STEP_REMOVE_PROP] = GetLastError();
    Result[STEP_GET_PROP] = (ULONG)(ULONG_PTR)GetPropW(Window, L"SandboxOwn");
    Drop(Surface);
    Drop(Target);
    Drop(Comp1);
    Drop(Comp);
    Drop(Chain);
    Drop(Media);
    Drop(Factory);
    Drop(Dxgi);
    Drop(Fence);
    Drop(Context);
    Drop(Device);
}

enum { SAME_TOKEN, LOW_INTEGRITY, RESTRICTED_LOW, APP_CONTAINER, KINDS };
static const char *const KindNames[KINDS] = {"same token", "low integrity", "restricted", "app container"};

static ULONG
Expected(int Kind, ULONG Step)
{
    switch (Step)
    {
        case STEP_CONTAINER:
            return Kind == APP_CONTAINER;
        case STEP_INTEGRITY:
            return Kind != SAME_TOKEN;
        case STEP_PIXEL:
            return COLOR;
        case STEP_OPEN_PARENT:
        case STEP_SET_PROP:
        case STEP_REMOVE_PROP:
            return Kind == SAME_TOKEN ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
        case STEP_GET_PROP:
            return Kind == SAME_TOKEN ? 0 : 5;
        case STEP_BY_NAME:
            return Kind == APP_CONTAINER ? 0x8876086a /* D3DERR_NOTAVAILABLE */ : S_OK;
        case STEP_COMP_TARGET:
            return E_ACCESSDENIED;
        case STEP_DWM_SET:
            return Kind == SAME_TOKEN ? S_OK : HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);
        default:
            return S_OK;
    }
}

static HANDLE
SandboxToken(int Kind)
{
    HANDLE Token = NULL, Copy = NULL;
    SID_AND_ATTRIBUTES Label = {};
    SID_IDENTIFIER_AUTHORITY Nt = SECURITY_NT_AUTHORITY;
    SID_AND_ATTRIBUTES Admins = {};

    OpenProcessToken(GetCurrentProcess(), MAXIMUM_ALLOWED, &Token);
    if (Kind == RESTRICTED_LOW)
    {
        AllocateAndInitializeSid(&Nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &Admins.Sid);
        ok(CreateRestrictedToken(Token, DISABLE_MAX_PRIVILEGE, 1, &Admins, 0, NULL, 0, NULL, &Copy), "No restricted token, error %lu\n",
           GetLastError());
        FreeSid(Admins.Sid);
    }
    else
    {
        DuplicateTokenEx(Token, MAXIMUM_ALLOWED, NULL, SecurityImpersonation, TokenPrimary, &Copy);
    }
    CloseHandle(Token);
    ConvertStringSidToSidW(L"S-1-16-4096", &Label.Sid);
    Label.Attributes = SE_GROUP_INTEGRITY;
    ok(SetTokenInformation(Copy, TokenIntegrityLevel, &Label, sizeof(Label) + GetLengthSid(Label.Sid)), "%s: no label, error %lu\n",
       KindNames[Kind], GetLastError());
    LocalFree(Label.Sid);
    return Copy;
}

static void
AllowContainer(PCWSTR Path, PSID Sid)
{
    EXPLICIT_ACCESS_W Access = {};
    PSECURITY_DESCRIPTOR Descriptor = NULL;
    PACL Old = NULL, New = NULL;

    if (GetNamedSecurityInfoW((LPWSTR)Path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, &Old, NULL, &Descriptor) != ERROR_SUCCESS)
        return;
    Access.grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
    Access.grfAccessMode = GRANT_ACCESS;
    Access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    Access.Trustee.ptstrName = (LPWSTR)Sid;
    if (SetEntriesInAclW(1, &Access, Old, &New) == ERROR_SUCCESS)
        SetNamedSecurityInfoW((LPWSTR)Path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, New, NULL);
    LocalFree(New);
    LocalFree(Descriptor);
}

static BOOL
StartChild(int Kind, HANDLE Section, PROCESS_INFORMATION *Info)
{
    STARTUPINFOEXW Startup = {};
    SECURITY_CAPABILITIES Capabilities = {};
    WCHAR Command[MAX_PATH + 96], Path[MAX_PATH];
    HANDLE Token = NULL;
    BYTE List[256];
    SIZE_T Size = sizeof(List);
    BOOL Started;

    GetModuleFileNameW(NULL, Path, _countof(Path));
    wsprintfW(Command, L"\"%s\" sandbox_sharing child %lx", Path, (ULONG)(ULONG_PTR)Section);
    Startup.StartupInfo.cb = sizeof(STARTUPINFOW);
    if (Kind == SAME_TOKEN)
        return CreateProcessW(NULL, Command, NULL, NULL, TRUE, 0, NULL, NULL, &Startup.StartupInfo, Info);
    if (Kind != APP_CONTAINER)
    {
        Token = SandboxToken(Kind);
        Started = CreateProcessAsUserW(Token, NULL, Command, NULL, NULL, TRUE, 0, NULL, NULL, &Startup.StartupInfo, Info);
        CloseHandle(Token);
        return Started;
    }

    HMODULE UserEnv = LoadLibraryW(L"userenv.dll");
    CREATE_CONTAINER Create = (CREATE_CONTAINER)GetProcAddress(UserEnv, "CreateAppContainerProfile");
    DELETE_CONTAINER Delete = (DELETE_CONTAINER)GetProcAddress(UserEnv, "DeleteAppContainerProfile");

    if (!Create || !Delete)
        return FALSE;
    Delete(L"LiberNTSandboxSharing");
    if (FAILED(Create(L"LiberNTSandboxSharing", L"LiberNT test", L"LiberNT test", NULL, 0, &Capabilities.AppContainerSid)))
        return FALSE;
    AllowContainer(Path, Capabilities.AppContainerSid);
    Startup.StartupInfo.cb = sizeof(Startup);
    Startup.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)List;
    InitializeProcThreadAttributeList(Startup.lpAttributeList, 1, 0, &Size);
    UpdateProcThreadAttribute(Startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &Capabilities, sizeof(Capabilities),
                              NULL, NULL);
    Started = CreateProcessW(NULL, Command, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &Startup.StartupInfo, Info);
    DeleteProcThreadAttributeList(Startup.lpAttributeList);
    FreeSid(Capabilities.AppContainerSid);
    return Started;
}

static ID3D11Texture2D *
SharedTexture(ID3D11Device *Device, UINT Misc)
{
    D3D11_TEXTURE2D_DESC Desc = {64, 64, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
                                 D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, Misc};
    ID3D11Texture2D *Texture = NULL;
    HRESULT Hr = Device->CreateTexture2D(&Desc, NULL, &Texture);

    ok(Hr == S_OK, "A texture with the flags %#x: %#lx\n", Misc, Hr);
    return Texture;
}

static HANDLE
ShareTexture(ID3D11Texture2D *Texture, DWORD Access, PCWSTR Name)
{
    SECURITY_ATTRIBUTES Inherit = {sizeof(Inherit), NULL, TRUE};
    IDXGIResource1 *Resource = NULL;
    HANDLE Handle = NULL;
    HRESULT Hr;

    if (!Texture)
        return NULL;
    Texture->QueryInterface(IID_IDXGIResource1, (void **)&Resource);
    Hr = Resource->CreateSharedHandle(&Inherit, Access, Name, &Handle);
    ok(Hr == S_OK, "CreateSharedHandle: %#lx\n", Hr);
    Resource->Release();
    return Handle;
}

static void
RunKind(ID3D11Device5 *Device, ID3D11DeviceContext4 *Context, int Kind, HWND Window)
{
    SECURITY_ATTRIBUTES Inherit = {sizeof(Inherit), NULL, TRUE};
    const UINT NtShared = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
    ID3D11Texture2D *Texture = SharedTexture(Device, NtShared), *Global = SharedTexture(Device, D3D11_RESOURCE_MISC_SHARED);
    ID3D11Texture2D *Keyed = SharedTexture(Device, D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX | D3D11_RESOURCE_MISC_SHARED_NTHANDLE);
    IDXGIKeyedMutex *Mutex = NULL;
    IDXGIResource *Resource = NULL;
    ID3D11Fence *Fence = NULL;
    HANDLE Handles[5] = {}, Section = NULL, GlobalHandle = NULL, SurfaceHandle = NULL;
    DWORD Pixels[64 * 64], Index;
    PROCESS_INFORMATION Info = {};
    EXCHANGE *Exchange;
    HRESULT Hr;

    if (!Texture || !Global || !Keyed)
        return;
    for (Index = 0; Index < _countof(Pixels); ++Index)
        Pixels[Index] = COLOR;
    Context->UpdateSubresource(Texture, 0, NULL, Pixels, 256, 0);
    Context->Flush();
    Handles[0] = ShareTexture(Texture, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, NULL);
    Handles[1] = ShareTexture(Texture, DXGI_SHARED_RESOURCE_READ, NULL);
    Handles[2] = ShareTexture(Texture, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, SHARED_NAME);
    Handles[3] = ShareTexture(Keyed, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, NULL);
    Global->QueryInterface(IID_IDXGIResource, (void **)&Resource);
    Resource->GetSharedHandle(&GlobalHandle);
    Resource->Release();
    Hr = Device->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_ID3D11Fence, (void **)&Fence);
    ok(Hr == S_OK, "CreateFence: %#lx\n", Hr);
    if (Fence)
        Fence->CreateSharedHandle(&Inherit, GENERIC_ALL, NULL, &Handles[4]);
    Hr = ((CREATE_SURFACE_HANDLE)GetProcAddress(LoadLibraryW(L"dcomp.dll"), "DCompositionCreateSurfaceHandle"))(
            COMPOSITIONOBJECT_ALL_ACCESS, NULL, &SurfaceHandle);
    ok(Hr == S_OK, "DCompositionCreateSurfaceHandle: %#lx\n", Hr);
    Hr = ((CREATE_SURFACE_HANDLE)GetProcAddress(LoadLibraryW(L"dcomp.dll"), "DCompositionCreateSurfaceHandle"))(
            COMPOSITIONOBJECT_ALL_ACCESS, &Inherit, &Section);
    ok(Hr == S_OK || broken(sizeof(void *) == 4 && Hr == E_INVALIDARG), "An inheritable composition handle: %#lx\n", Hr);
    SetHandleInformation(SurfaceHandle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    Keyed->QueryInterface(IID_IDXGIKeyedMutex, (void **)&Mutex);
    Mutex->AcquireSync(0, INFINITE);

    Section = CreateFileMappingW(INVALID_HANDLE_VALUE, &Inherit, PAGE_READWRITE, 0, sizeof(*Exchange), NULL);
    Exchange = (EXCHANGE *)MapViewOfFile(Section, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(*Exchange));
    FillMemory(Exchange, sizeof(*Exchange), 0xee);
    Exchange->Texture = (ULONG_PTR)Handles[0];
    Exchange->ReadOnly = (ULONG_PTR)Handles[1];
    Exchange->Global = (ULONG_PTR)GlobalHandle;
    Exchange->Keyed = (ULONG_PTR)Handles[3];
    Exchange->Fence = (ULONG_PTR)Handles[4];
    Exchange->Surface = (ULONG_PTR)SurfaceHandle;
    Exchange->Window = (ULONG_PTR)Window;
    Exchange->Parent = GetCurrentProcessId();
    SetPropW(Window, L"SandboxOwn", (HANDLE)5);
    if (StartChild(Kind, Section, &Info))
    {
        Mutex->ReleaseSync(1);
        WaitForSingleObject(Info.hProcess, INFINITE);
        GetExitCodeProcess(Info.hProcess, &Index);
        ok(Index == 0, "%s: the process ended with %#lx\n", KindNames[Kind], Index);
        CloseHandle(Info.hThread);
        CloseHandle(Info.hProcess);
        for (Index = 0; Index < STEP_COUNT; ++Index)
            /* TODO: LiberNT's kernel has no integrity check on process handles; a missing name in an app container has another code */
            todo_if(is_reactos() && Exchange->Result[Index] != Expected(Kind, Index) &&
                    (Index == STEP_OPEN_PARENT || (Index == STEP_BY_NAME && FAILED(Exchange->Result[Index]))))
            ok(Exchange->Result[Index] == Expected(Kind, Index), "%s: %s gave %#lx, expected %#lx\n", KindNames[Kind],
               StepNames[Index], Exchange->Result[Index], Expected(Kind, Index));
        ok(Fence && Fence->GetCompletedValue() == 7, "%s: the fence did not reach 7\n", KindNames[Kind]);
        ok_hex(Mutex->AcquireSync(2, 0), S_OK);
    }
    else
    {
        ok(FALSE, "%s: no process, error %lu\n", KindNames[Kind], GetLastError());
    }
    UnmapViewOfFile(Exchange);
    CloseHandle(Section);
    for (Index = 0; Index < _countof(Handles); ++Index)
        CloseHandle(Handles[Index]);
    CloseHandle(SurfaceHandle);
    Drop(Mutex);
    Drop(Fence);
    Drop(Keyed);
    Drop(Global);
    Drop(Texture);
}

static LONG WINAPI
EndChild(EXCEPTION_POINTERS *Fault)
{
    ExitProcess(Fault->ExceptionRecord->ExceptionCode);
}

START_TEST(sandbox_sharing)
{
    ID3D11DeviceContext4 *Context = NULL;
    ID3D11Device5 *Device;
    HWND Window;
    HRESULT Hr;
    char **Argv;
    int Argc = winetest_get_mainargs(&Argv), Kind;

    if (Argc >= 4 && !strcmp(Argv[2], "child"))
    {
        HANDLE Section = (HANDLE)(ULONG_PTR)strtoul(Argv[3], NULL, 16);
        EXCHANGE *Exchange = (EXCHANGE *)MapViewOfFile(Section, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(*Exchange));

        SetUnhandledExceptionFilter(EndChild);
        if (!Exchange)
            ExitProcess(GetLastError());
        RunChild(Exchange);
        ExitProcess(0);
    }
    Device = CreateDevice(&Context, &Hr);
    ok(Device != NULL && Context != NULL, "No device: %#lx\n", Hr);
    if (!Device || !Context)
        return;
    Window = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, NULL, NULL, NULL, NULL);
    for (Kind = 0; Kind < KINDS; ++Kind)
        RunKind(Device, Context, Kind, Window);
    DestroyWindow(Window);
    Drop(Context);
    Drop(Device);
}

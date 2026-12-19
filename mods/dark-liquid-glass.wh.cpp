// ==WindhawkMod==
// @id dark-liquid-glass
// @name Dark Liquid Glass
// @description Draws refracting dark liquid glass behind the Windows 11 shell and clears the panel fills so the glass can show.
// @version 1.1.1
// @author Dark Liquid Glass
// @include explorer.exe
// @include StartMenuExperienceHost.exe
// @include SearchHost.exe
// @include ShellExperienceHost.exe
// @include ShellHost.exe
// @include SystemSettings.exe
// @include notepad.exe
// @architecture x86-64
// @compilerOptions -lole32 -loleaut32 -lruntimeobject -lwindowsapp -luuid -ldxguid -luser32 -lgdi32 -ldwmapi -ld3d11 -ld2d1 -ldcomp -limm32 -luxtheme
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Dark Liquid Glass

Places a click-through glass window directly behind each supported surface.
The glass captures the pixels behind that surface, blurs them, and bends them
along the edge with a displacement map. The wallpaper and the windows behind
refract through the panel. This is a lens, not a blur brush.

This mod also clears the shell panel fills, sets the dark text and chip
colors, and darkens Win32 menus. Compile and enable this one mod. The Windows
11 styler mods are not required. Disable those stylers if they are already
installed, because only one XAML diagnostics consumer can run in explorer.exe.

## Surfaces

- Taskbar, including secondary taskbars
- Start menu and Search
- Notification Center and Quick Settings
- File Explorer windows
- Settings
- Notepad
- Menus and flyout windows in those processes

Add another program in Windhawk's custom process inclusion list to glass its
top-level windows.

## Notes

- Glass windows are hidden from screenshots and screen recording, otherwise
  the glass would capture itself.
- Supported surface windows are also hidden from capture, so their icons are
  not baked into the glass. Those windows are also missing from screenshots
  while the mod is enabled.
- Turn off energy saver and turn on transparency effects.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- refraction: 26
  $name: Refraction
  $description: How far pixels shift at the edge of the glass, in pixels.
- bezelWidth: 18
  $name: Lens width
  $description: How far the refraction reaches in from the edge, in pixels.
- blur: 5
  $name: Blur
  $description: Blur applied before refraction, in pixels. Keep this low so the glass stays clear.
- dispersion: 2
  $name: Dispersion
  $description: Color separation at the refracted edge, in pixels. 0 turns it off.
- cornerRadius: 18
  $name: Corner radius
- tintColor: "#8C141414"
  $name: Tint
  $description: Dark tint over the glass, #AARRGGBB.
- rimHighlight: 48
  $name: Rim highlight
  $description: Specular edge strength, from 0 to 100.
- taskbarInset: 8
  $name: Taskbar inset
  $description: Gap between the taskbar glass and the screen edge, in pixels.
*/
// ==/WindhawkModSettings==

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <inspectable.h>
#include <roapi.h>
#include <dwmapi.h>
#include <imm.h>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <dcomp.h>

#ifdef GetCurrentTime
#undef GetCurrentTime
#endif

#include <algorithm>
#include <cwctype>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <ocidl.h>
#include <uxtheme.h>
#include <windhawk_utils.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace capture = winrt::Windows::Graphics::Capture;
namespace directx = winrt::Windows::Graphics::DirectX;
namespace direct3d11 = winrt::Windows::Graphics::DirectX::Direct3D11;

static constexpr GUID kIID_CaptureItemInterop{
    0x3628E81B, 0x3CAC, 0x4C60,
    {0xB7, 0xF4, 0x23, 0xCE, 0x0E, 0x0C, 0x33, 0x56}};
static constexpr GUID kIID_DxgiInterfaceAccess{
    0xA9B3D012, 0x3DF2, 0x4EE3,
    {0xB8, 0xD1, 0x86, 0x95, 0xF4, 0x57, 0xD3, 0xC1}};
static constexpr GUID kIID_GraphicsCaptureItem{
    0x79C3F95B, 0x31F7, 0x4EC2,
    {0xA4, 0x64, 0x63, 0x2E, 0xF5, 0xD3, 0x07, 0x60}};

struct ICaptureItemInterop : ::IUnknown {
    virtual HRESULT __stdcall CreateForWindow(HWND window, REFIID riid,
                                              void** result) = 0;
    virtual HRESULT __stdcall CreateForMonitor(HMONITOR monitor, REFIID riid,
                                               void** result) = 0;
};

struct IDxgiInterfaceAccess : ::IUnknown {
    virtual HRESULT __stdcall GetInterface(REFIID iid, void** p) = 0;
};

extern "C" HRESULT __stdcall CreateDirect3D11DeviceFromDXGIDevice(
    IDXGIDevice* dxgiDevice, IInspectable** graphicsDevice);

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

#ifndef DWMWA_CLOAKED
#define DWMWA_CLOAKED 14
#endif

#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif

#ifndef DWMSBT_NONE
#define DWMSBT_NONE 1
#endif

#ifndef DWMSBT_AUTO
#define DWMSBT_AUTO 0
#endif

static const wchar_t kGlassClass[] = L"WindhawkDarkLiquidGlass";
static const wchar_t kHostClass[] = L"WindhawkDarkLiquidGlassHost";
static constexpr UINT_PTR kTimerId = 1;
static constexpr UINT kTimerIntervalMs = 80;

enum ACCENT_STATE {
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
};

struct ACCENT_POLICY {
    ACCENT_STATE AccentState;
    DWORD AccentFlags;
    DWORD GradientColor;
    DWORD AnimationId;
};

struct WINCOMPATTRDATA {
    DWORD Attribute;
    PVOID Data;
    ULONG DataSize;
};

using SetWindowCompositionAttribute_t = BOOL(WINAPI*)(HWND, WINCOMPATTRDATA*);

struct Settings {
    int refraction = 26;
    int bezelWidth = 18;
    int blur = 5;
    int dispersion = 2;
    int cornerRadius = 18;
    int rimHighlight = 48;
    int taskbarInset = 8;
    UINT32 tintArgb = 0x8C141414;
};

struct Surface {
    HWND target = nullptr;
    HWND glass = nullptr;
    RECT rect{};
    RECT region{};
    RECT monitor{};
    int radius = 0;
    int bezel = 0;
    int refraction = 0;
    float blur = 0;
    float dispersion = 0;
    float rim = 0;
    UINT32 tintArgb = 0;
    bool shapeDirty = true;
    bool backdropCleared = false;
    winrt::com_ptr<IDXGISwapChain1> swapChain;
    winrt::com_ptr<ID2D1Bitmap1> targetBitmap;
    winrt::com_ptr<IDCompositionTarget> dcompTarget;
    winrt::com_ptr<IDCompositionVisual> dcompVisual;
    winrt::com_ptr<ID3D11Texture2D> regionTexture;
    winrt::com_ptr<ID2D1Bitmap1> regionBitmap;
    winrt::com_ptr<ID2D1RoundedRectangleGeometry> clip;
    winrt::com_ptr<ID2D1Bitmap1> lensMap;
    winrt::com_ptr<ID2D1SolidColorBrush> tintBrush;
    winrt::com_ptr<ID2D1LinearGradientBrush> rimBrush;
    int width = 0;
    int height = 0;
    int regionWidth = 0;
    int regionHeight = 0;
};

Settings g_settings;
std::mutex g_mutex;
std::thread g_thread;
std::atomic<bool> g_stop{false};
std::atomic<int> g_callbacks{0};
HWND g_messageWindow = nullptr;
HINSTANCE g_instance = nullptr;
std::wstring g_processName;
SetWindowCompositionAttribute_t g_setWindowCompositionAttribute = nullptr;

winrt::com_ptr<ID3D11Device> g_d3dDevice;
winrt::com_ptr<ID3D11DeviceContext> g_d3dContext;
winrt::com_ptr<IDXGIDevice> g_dxgiDevice;
winrt::com_ptr<ID2D1Factory1> g_d2dFactory;
winrt::com_ptr<ID2D1Device> g_d2dDevice;
winrt::com_ptr<ID2D1DeviceContext> g_d2dContext;
winrt::com_ptr<IDCompositionDevice> g_dcompDevice;
direct3d11::IDirect3DDevice g_captureDevice{nullptr};
winrt::com_ptr<ID2D1Effect> g_borderEffect;
winrt::com_ptr<ID2D1Effect> g_blurEffect;
winrt::com_ptr<ID2D1Effect> g_displacementEffect;
winrt::com_ptr<ID2D1Effect> g_redMatrix;
winrt::com_ptr<ID2D1Effect> g_blueMatrix;

std::unordered_map<HWND, Surface> g_surfaces;
std::unordered_map<HMONITOR, capture::GraphicsCaptureItem> g_captureItems;
std::unordered_map<HMONITOR, capture::Direct3D11CaptureFramePool> g_framePools;
std::unordered_map<HMONITOR, capture::GraphicsCaptureSession> g_sessions;
std::unordered_map<HMONITOR, winrt::event_token> g_frameTokens;
std::unordered_map<HMONITOR, RECT> g_monitorRects;

std::wstring CurrentProcessName() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    const wchar_t* name = wcsrchr(path, L'\\');
    std::wstring file = name ? name + 1 : path;
    for (wchar_t& ch : file) {
        ch = static_cast<wchar_t>(towlower(ch));
    }
    return file;
}

bool ClassIs(HWND hwnd, const wchar_t* className) {
    wchar_t name[128]{};
    return GetClassNameW(hwnd, name, ARRAYSIZE(name)) &&
           _wcsicmp(name, className) == 0;
}

bool IsKnownShellProcess() {
    return g_processName == L"explorer.exe" ||
           g_processName == L"startmenuexperiencehost.exe" ||
           g_processName == L"searchhost.exe" ||
           g_processName == L"shellexperiencehost.exe" ||
           g_processName == L"shellhost.exe" ||
           g_processName == L"systemsettings.exe";
}

bool IsClassicProcess() {
    return g_processName == L"notepad.exe" || !IsKnownShellProcess();
}

bool IsCloaked(HWND hwnd) {
    BOOL cloaked = FALSE;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked,
                                           sizeof(cloaked))) &&
           cloaked;
}

bool IsUsableWindow(HWND hwnd) {
    if (!hwnd || !IsWindowVisible(hwnd) || IsIconic(hwnd) || IsCloaked(hwnd)) {
        return false;
    }
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect)) {
        return false;
    }
    return (rect.right - rect.left) >= 48 && (rect.bottom - rect.top) >= 28;
}

bool CoversMostOfMonitor(HWND hwnd) {
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect)) {
        return true;
    }
    HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) {
        return true;
    }
    int monitorArea = (info.rcMonitor.right - info.rcMonitor.left) *
                      (info.rcMonitor.bottom - info.rcMonitor.top);
    int windowArea = (rect.right - rect.left) * (rect.bottom - rect.top);
    return monitorArea > 0 && windowArea > monitorArea * 9 / 10;
}

bool IsOwnWindow(HWND hwnd) {
    return ClassIs(hwnd, kGlassClass) || ClassIs(hwnd, kHostClass);
}

void AddUnique(std::vector<HWND>& targets, HWND hwnd) {
    if (hwnd && std::find(targets.begin(), targets.end(), hwnd) == targets.end()) {
        targets.push_back(hwnd);
    }
}

HWND SettingsFrameWindow() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND hwnd, LPARAM param) -> BOOL {
            if (!ClassIs(hwnd, L"ApplicationFrameWindow")) {
                return TRUE;
            }
            HWND core = nullptr;
            while ((core = FindWindowExW(hwnd, core, L"Windows.UI.Core.CoreWindow",
                                         nullptr)) != nullptr) {
                DWORD pid = 0;
                GetWindowThreadProcessId(core, &pid);
                if (pid == GetCurrentProcessId()) {
                    *reinterpret_cast<HWND*>(param) = hwnd;
                    return FALSE;
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

void CollectTargets(std::vector<HWND>& targets) {
    targets.clear();
    EnumWindows(
        [](HWND hwnd, LPARAM param) -> BOOL {
            auto* targets = reinterpret_cast<std::vector<HWND>*>(param);
            if (IsOwnWindow(hwnd) || !IsUsableWindow(hwnd)) {
                return TRUE;
            }

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            LONG style = GetWindowLongW(hwnd, GWL_STYLE);

            if (ClassIs(hwnd, L"Shell_TrayWnd") ||
                ClassIs(hwnd, L"Shell_SecondaryTrayWnd")) {
                if (pid == GetCurrentProcessId()) {
                    AddUnique(*targets, hwnd);
                }
                return TRUE;
            }

            if (g_processName == L"explorer.exe" &&
                ClassIs(hwnd, L"CabinetWClass") &&
                pid == GetCurrentProcessId()) {
                AddUnique(*targets, hwnd);
                return TRUE;
            }

            if ((g_processName == L"startmenuexperiencehost.exe" ||
                 g_processName == L"searchhost.exe" ||
                 g_processName == L"shellexperiencehost.exe" ||
                 g_processName == L"shellhost.exe") &&
                ClassIs(hwnd, L"Windows.UI.Core.CoreWindow") &&
                pid == GetCurrentProcessId() && !CoversMostOfMonitor(hwnd)) {
                AddUnique(*targets, hwnd);
                return TRUE;
            }

            if (pid == GetCurrentProcessId() && (style & WS_POPUP) &&
                !(style & WS_CHILD) && !CoversMostOfMonitor(hwnd)) {
                AddUnique(*targets, hwnd);
                return TRUE;
            }

            if (IsClassicProcess() && pid == GetCurrentProcessId() &&
                !(style & WS_CHILD) && GetWindow(hwnd, GW_OWNER) == nullptr &&
                !CoversMostOfMonitor(hwnd)) {
                wchar_t title[8]{};
                if (GetWindowTextW(hwnd, title, ARRAYSIZE(title)) > 0 ||
                    ClassIs(hwnd, L"Notepad")) {
                    AddUnique(*targets, hwnd);
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&targets));

    if (g_processName == L"systemsettings.exe") {
        HWND frame = SettingsFrameWindow();
        if (IsUsableWindow(frame)) {
            AddUnique(targets, frame);
        }
    }
}

UINT32 ParseTint(PCWSTR text) {
    if (!text || text[0] != L'#' || wcslen(text) != 9) {
        return 0x8C141414;
    }
    return static_cast<UINT32>(wcstoul(text + 1, nullptr, 16));
}

void LoadSettings() {
    Settings settings;
    settings.refraction = Wh_GetIntSetting(L"refraction");
    settings.bezelWidth = std::max(1, Wh_GetIntSetting(L"bezelWidth"));
    settings.blur = std::max(0, Wh_GetIntSetting(L"blur"));
    settings.dispersion = std::max(0, Wh_GetIntSetting(L"dispersion"));
    settings.cornerRadius = std::max(0, Wh_GetIntSetting(L"cornerRadius"));
    settings.rimHighlight =
        std::clamp(Wh_GetIntSetting(L"rimHighlight"), 0, 100);
    settings.taskbarInset = std::max(0, Wh_GetIntSetting(L"taskbarInset"));
    PCWSTR tint = Wh_GetStringSetting(L"tintColor");
    settings.tintArgb = ParseTint(tint);
    Wh_FreeStringSetting(tint);

    std::lock_guard lock(g_mutex);
    g_settings = settings;
    for (auto& entry : g_surfaces) {
        entry.second.shapeDirty = true;
    }
}

D2D1_COLOR_F ColorFromArgb(UINT32 argb) {
    return D2D1::ColorF(((argb >> 16) & 0xFF) / 255.0f,
                        ((argb >> 8) & 0xFF) / 255.0f, (argb & 0xFF) / 255.0f,
                        ((argb >> 24) & 0xFF) / 255.0f);
}

bool CreateDevices() {
    if (g_d3dDevice) {
        return true;
    }

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                  D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels),
        D3D11_SDK_VERSION, g_d3dDevice.put(), nullptr, g_d3dContext.put());
    if (FAILED(hr)) {
        Wh_Log(L"D3D11CreateDevice failed hr=0x%08X", hr);
        return false;
    }

    try {
        g_dxgiDevice = g_d3dDevice.as<IDXGIDevice>();
        D2D1_FACTORY_OPTIONS options{};
        winrt::check_hresult(D2D1CreateFactory(
            D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), &options,
            reinterpret_cast<void**>(g_d2dFactory.put())));
        winrt::check_hresult(
            g_d2dFactory->CreateDevice(g_dxgiDevice.get(), g_d2dDevice.put()));
        winrt::check_hresult(g_d2dDevice->CreateDeviceContext(
            D2D1_DEVICE_CONTEXT_OPTIONS_NONE, g_d2dContext.put()));

        winrt::com_ptr<IInspectable> inspectable;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(
            g_dxgiDevice.get(), inspectable.put()));
        g_captureDevice = inspectable.as<direct3d11::IDirect3DDevice>();

        winrt::check_hresult(DCompositionCreateDevice(
            g_dxgiDevice.get(), __uuidof(IDCompositionDevice),
            g_dcompDevice.put_void()));

        winrt::check_hresult(
            g_d2dContext->CreateEffect(CLSID_D2D1Border, g_borderEffect.put()));
        g_borderEffect->SetValue(D2D1_BORDER_PROP_EDGE_MODE_X,
                                 D2D1_BORDER_EDGE_MODE_CLAMP);
        g_borderEffect->SetValue(D2D1_BORDER_PROP_EDGE_MODE_Y,
                                 D2D1_BORDER_EDGE_MODE_CLAMP);
        winrt::check_hresult(g_d2dContext->CreateEffect(CLSID_D2D1GaussianBlur,
                                                        g_blurEffect.put()));
        winrt::check_hresult(g_d2dContext->CreateEffect(
            CLSID_D2D1DisplacementMap, g_displacementEffect.put()));
        g_displacementEffect->SetValue(D2D1_DISPLACEMENTMAP_PROP_X_CHANNEL_SELECT,
                                       D2D1_CHANNEL_SELECTOR_R);
        g_displacementEffect->SetValue(D2D1_DISPLACEMENTMAP_PROP_Y_CHANNEL_SELECT,
                                       D2D1_CHANNEL_SELECTOR_G);

        winrt::check_hresult(
            g_d2dContext->CreateEffect(CLSID_D2D1ColorMatrix, g_redMatrix.put()));
        winrt::check_hresult(
            g_d2dContext->CreateEffect(CLSID_D2D1ColorMatrix, g_blueMatrix.put()));
        D2D1_MATRIX_5X4_F red{};
        red.m[0][0] = 1;
        red.m[3][3] = 0.28f;
        D2D1_MATRIX_5X4_F blue{};
        blue.m[2][2] = 1;
        blue.m[3][3] = 0.28f;
        g_redMatrix->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, red);
        g_blueMatrix->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, blue);
    } catch (winrt::hresult_error const& error) {
        Wh_Log(L"device setup failed hr=0x%08X", error.code().value);
        return false;
    }
    return true;
}

void SetBackdrop(HWND hwnd, int backdrop) {
    DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop,
                          sizeof(backdrop));
}

void PrepareTargetWindow(HWND hwnd, bool classic) {
    SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE);

    if (IsKnownShellProcess() || classic) {
        MARGINS margins{-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(hwnd, &margins);
        SetBackdrop(hwnd, DWMSBT_NONE);
    }

    if (classic && g_setWindowCompositionAttribute) {
        ACCENT_POLICY policy{};
        policy.AccentState = ACCENT_ENABLE_TRANSPARENTGRADIENT;
        policy.GradientColor = 0x66141414;
        WINCOMPATTRDATA data{19, &policy, sizeof(policy)};
        g_setWindowCompositionAttribute(hwnd, &data);
    }
}

void RestoreTargetWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }
    SetWindowDisplayAffinity(hwnd, WDA_NONE);
    if (IsKnownShellProcess() || IsClassicProcess()) {
        SetBackdrop(hwnd, DWMSBT_AUTO);
    }
    if (IsClassicProcess() && g_setWindowCompositionAttribute) {
        ACCENT_POLICY policy{};
        policy.AccentState = ACCENT_DISABLED;
        WINCOMPATTRDATA data{19, &policy, sizeof(policy)};
        g_setWindowCompositionAttribute(hwnd, &data);
    }
}

HWND CreateGlassWindow() {
    HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT |
            WS_EX_NOREDIRECTIONBITMAP,
        kGlassClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_instance,
        nullptr);
    if (hwnd) {
        SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE);
    }
    return hwnd;
}

bool EnsureSurfaceSwapChain(Surface& surface, int width, int height) {
    if (surface.swapChain && surface.targetBitmap && surface.width == width &&
        surface.height == height) {
        return true;
    }

    surface.targetBitmap = nullptr;
    try {
        if (surface.swapChain) {
            winrt::check_hresult(surface.swapChain->ResizeBuffers(
                2, width, height, DXGI_FORMAT_B8G8R8A8_UNORM, 0));
        } else {
            winrt::com_ptr<IDXGIAdapter> adapter;
            winrt::check_hresult(g_dxgiDevice->GetAdapter(adapter.put()));
            winrt::com_ptr<IDXGIFactory2> factory;
            winrt::check_hresult(adapter->GetParent(__uuidof(IDXGIFactory2),
                                                    factory.put_void()));
            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.Width = width;
            desc.Height = height;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 2;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            winrt::check_hresult(factory->CreateSwapChainForComposition(
                g_d3dDevice.get(), &desc, nullptr, surface.swapChain.put()));

            winrt::check_hresult(
                g_dcompDevice->CreateTargetForHwnd(surface.glass, TRUE,
                                                   surface.dcompTarget.put()));
            winrt::check_hresult(
                g_dcompDevice->CreateVisual(surface.dcompVisual.put()));
            winrt::check_hresult(
                surface.dcompVisual->SetContent(surface.swapChain.get()));
            winrt::check_hresult(
                surface.dcompTarget->SetRoot(surface.dcompVisual.get()));
            winrt::check_hresult(g_dcompDevice->Commit());
        }

        winrt::com_ptr<IDXGISurface> backBuffer;
        winrt::check_hresult(surface.swapChain->GetBuffer(
            0, __uuidof(IDXGISurface), backBuffer.put_void()));
        D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                              D2D1_ALPHA_MODE_PREMULTIPLIED));
        winrt::check_hresult(g_d2dContext->CreateBitmapFromDxgiSurface(
            backBuffer.get(), &props, surface.targetBitmap.put()));
    } catch (winrt::hresult_error const& error) {
        Wh_Log(L"swap chain failed hr=0x%08X", error.code().value);
        surface.swapChain = nullptr;
        surface.targetBitmap = nullptr;
        return false;
    }

    surface.width = width;
    surface.height = height;
    surface.shapeDirty = true;
    return true;
}

bool EnsureRegion(Surface& surface, int width, int height) {
    if (surface.regionTexture && surface.regionBitmap &&
        surface.regionWidth == width && surface.regionHeight == height) {
        return true;
    }

    surface.regionBitmap = nullptr;
    surface.regionTexture = nullptr;
    surface.lensMap = nullptr;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(g_d3dDevice->CreateTexture2D(&desc, nullptr,
                                            surface.regionTexture.put()))) {
        return false;
    }

    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    if (FAILED(g_d2dContext->CreateBitmapFromDxgiSurface(
            surface.regionTexture.as<IDXGISurface>().get(), &props,
            surface.regionBitmap.put()))) {
        surface.regionTexture = nullptr;
        return false;
    }

    surface.regionWidth = width;
    surface.regionHeight = height;
    surface.shapeDirty = true;
    return true;
}

bool BuildLensMap(Surface& surface) {
    int width = surface.regionWidth;
    int height = surface.regionHeight;
    if (width <= 0 || height <= 0) {
        return false;
    }

    double glassWidth = surface.rect.right - surface.rect.left;
    double glassHeight = surface.rect.bottom - surface.rect.top;
    double originX = surface.rect.left - surface.region.left;
    double originY = surface.rect.top - surface.region.top;
    double centerX = originX + glassWidth * 0.5;
    double centerY = originY + glassHeight * 0.5;
    double halfMin = std::min(glassWidth, glassHeight) * 0.5;
    double bezel = std::clamp(static_cast<double>(surface.bezel), 1.0, halfMin);
    double fieldRadius = std::clamp(
        std::max(static_cast<double>(surface.radius), bezel), 0.0, halfMin);
    double innerHalfWidth = glassWidth * 0.5 - fieldRadius;
    double innerHalfHeight = glassHeight * 0.5 - fieldRadius;
    double sign = surface.refraction >= 0 ? 1.0 : -1.0;

    auto signedDistance = [&](double x, double y) {
        double qx = std::abs(x - centerX) - innerHalfWidth;
        double qy = std::abs(y - centerY) - innerHalfHeight;
        double outsideX = std::max(qx, 0.0);
        double outsideY = std::max(qy, 0.0);
        return std::sqrt(outsideX * outsideX + outsideY * outsideY) +
               std::min(std::max(qx, qy), 0.0) - fieldRadius;
    };

    std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        double fy = y + 0.5;
        for (int x = 0; x < width; ++x) {
            double fx = x + 0.5;
            double offsetX = 0;
            double offsetY = 0;
            double depth = -signedDistance(fx, fy);
            if (depth < bezel) {
                double gradX = signedDistance(fx + 0.75, fy) -
                               signedDistance(fx - 0.75, fy);
                double gradY = signedDistance(fx, fy + 0.75) -
                               signedDistance(fx, fy - 0.75);
                double length = std::sqrt(gradX * gradX + gradY * gradY);
                if (length > 0.0001) {
                    double t = 1.0 - std::clamp(depth / bezel, 0.0, 1.0);
                    double amount = t * t;
                    offsetX = sign * gradX / length * amount;
                    offsetY = sign * gradY / length * amount;
                }
            }
            size_t index = (static_cast<size_t>(y) * width + x) * 4;
            pixels[index + 0] = 0x80;
            pixels[index + 1] = static_cast<BYTE>(std::clamp(
                static_cast<int>(std::lround(128.0 + offsetY * 127.0)), 0, 255));
            pixels[index + 2] = static_cast<BYTE>(std::clamp(
                static_cast<int>(std::lround(128.0 + offsetX * 127.0)), 0, 255));
            pixels[index + 3] = 0xFF;
        }
    }

    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    surface.lensMap = nullptr;
    HRESULT hr = g_d2dContext->CreateBitmap(
        D2D1::SizeU(width, height), pixels.data(), width * 4, &props,
        surface.lensMap.put());
    return SUCCEEDED(hr);
}

bool EnsureShape(Surface& surface) {
    if (!surface.shapeDirty && surface.clip &&
        (surface.refraction == 0 || surface.lensMap)) {
        return true;
    }

    float width = static_cast<float>(surface.width);
    float height = static_cast<float>(surface.height);
    float radius = static_cast<float>(surface.radius);
    surface.clip = nullptr;
    surface.tintBrush = nullptr;
    surface.rimBrush = nullptr;
    surface.lensMap = nullptr;

    if (FAILED(g_d2dFactory->CreateRoundedRectangleGeometry(
            D2D1::RoundedRect(D2D1::RectF(0, 0, width, height), radius, radius),
            surface.clip.put()))) {
        return false;
    }

    if ((surface.tintArgb >> 24) != 0) {
        g_d2dContext->CreateSolidColorBrush(ColorFromArgb(surface.tintArgb),
                                            surface.tintBrush.put());
    }

    if (surface.rim > 0) {
        D2D1_GRADIENT_STOP stops[] = {
            {0.0f, D2D1::ColorF(1, 1, 1, surface.rim)},
            {0.45f, D2D1::ColorF(1, 1, 1, surface.rim * 0.22f)},
            {1.0f, D2D1::ColorF(0.72f, 0.80f, 1.0f, surface.rim * 0.10f)},
        };
        winrt::com_ptr<ID2D1GradientStopCollection> collection;
        if (SUCCEEDED(g_d2dContext->CreateGradientStopCollection(
                stops, ARRAYSIZE(stops), collection.put()))) {
            g_d2dContext->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0),
                                                    D2D1::Point2F(width, height)),
                collection.get(), surface.rimBrush.put());
        }
    }

    if (surface.refraction != 0 && !BuildLensMap(surface)) {
        return false;
    }

    surface.shapeDirty = false;
    return true;
}

bool CopyRegion(Surface& surface, ID3D11Texture2D* frameTexture,
                RECT const& monitorRect) {
    int width = surface.region.right - surface.region.left;
    int height = surface.region.bottom - surface.region.top;
    if (width <= 0 || height <= 0 || !EnsureRegion(surface, width, height)) {
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    frameTexture->GetDesc(&desc);
    int left = surface.region.left - monitorRect.left;
    int top = surface.region.top - monitorRect.top;
    if (left < 0 || top < 0 || left + width > static_cast<int>(desc.Width) ||
        top + height > static_cast<int>(desc.Height)) {
        return false;
    }

    D3D11_BOX box{};
    box.left = static_cast<UINT>(left);
    box.top = static_cast<UINT>(top);
    box.front = 0;
    box.right = static_cast<UINT>(left + width);
    box.bottom = static_cast<UINT>(top + height);
    box.back = 1;
    g_d3dContext->CopySubresourceRegion(surface.regionTexture.get(), 0, 0, 0, 0,
                                        frameTexture, 0, &box);
    return true;
}

void DrawSurface(Surface& surface) {
    if (!surface.targetBitmap || !surface.regionBitmap || !EnsureShape(surface)) {
        return;
    }

    g_borderEffect->SetInput(0, surface.regionBitmap.get());
    g_blurEffect->SetInputEffect(0, g_borderEffect.get());
    g_blurEffect->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION,
                           surface.blur);

    ID2D1Effect* output = g_blurEffect.get();
    if (surface.refraction != 0 && surface.lensMap) {
        g_displacementEffect->SetInputEffect(0, g_blurEffect.get());
        g_displacementEffect->SetInput(1, surface.lensMap.get());
        g_displacementEffect->SetValue(
            D2D1_DISPLACEMENTMAP_PROP_SCALE,
            2.0f * static_cast<float>(std::abs(surface.refraction)));
        output = g_displacementEffect.get();
    }

    D2D1_POINT_2F offset = D2D1::Point2F(
        static_cast<float>(surface.region.left - surface.rect.left),
        static_cast<float>(surface.region.top - surface.rect.top));

    g_d2dContext->SetTarget(surface.targetBitmap.get());
    g_d2dContext->BeginDraw();
    g_d2dContext->Clear(D2D1::ColorF(0, 0, 0, 0));
    g_d2dContext->PushLayer(
        D2D1::LayerParameters1(D2D1::InfiniteRect(), surface.clip.get(),
                               D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                               D2D1::IdentityMatrix(), 1.0f, nullptr,
                               D2D1_LAYER_OPTIONS1_NONE),
        nullptr);
    g_d2dContext->DrawImage(output, &offset, nullptr,
                            D2D1_INTERPOLATION_MODE_LINEAR,
                            D2D1_COMPOSITE_MODE_SOURCE_OVER);

    if (surface.dispersion > 0 && surface.refraction != 0) {
        g_redMatrix->SetInputEffect(0, output);
        g_blueMatrix->SetInputEffect(0, output);
        D2D1_POINT_2F redOffset = offset;
        D2D1_POINT_2F blueOffset = offset;
        redOffset.x -= surface.dispersion;
        blueOffset.x += surface.dispersion;
        g_d2dContext->DrawImage(g_redMatrix.get(), &redOffset, nullptr,
                                D2D1_INTERPOLATION_MODE_LINEAR,
                                D2D1_COMPOSITE_MODE_SOURCE_OVER);
        g_d2dContext->DrawImage(g_blueMatrix.get(), &blueOffset, nullptr,
                                D2D1_INTERPOLATION_MODE_LINEAR,
                                D2D1_COMPOSITE_MODE_SOURCE_OVER);
    }

    if (surface.tintBrush) {
        g_d2dContext->FillRectangle(
            D2D1::RectF(0, 0, static_cast<float>(surface.width),
                        static_cast<float>(surface.height)),
            surface.tintBrush.get());
    }
    if (surface.rimBrush) {
        float inset = 0.75f;
        g_d2dContext->DrawRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(inset, inset, surface.width - inset,
                            surface.height - inset),
                std::max(0.0f, surface.radius - inset),
                std::max(0.0f, surface.radius - inset)),
            surface.rimBrush.get(), 1.25f);
    }
    g_d2dContext->PopLayer();
    HRESULT hr = g_d2dContext->EndDraw();
    g_d2dContext->SetTarget(nullptr);
    if (SUCCEEDED(hr)) {
        surface.swapChain->Present(0, 0);
    }
}

void OnFrame(HMONITOR monitor,
             capture::Direct3D11CaptureFramePool const& sender) {
    g_callbacks.fetch_add(1);
    try {
        auto frame = sender.TryGetNextFrame();
        if (frame) {
            std::lock_guard lock(g_mutex);
            auto surface = frame.Surface();
            winrt::com_ptr<IDxgiInterfaceAccess> access;
            winrt::check_hresult(
                reinterpret_cast<::IUnknown*>(winrt::get_abi(surface))
                    ->QueryInterface(kIID_DxgiInterfaceAccess,
                                     access.put_void()));
            winrt::com_ptr<ID3D11Texture2D> frameTexture;
            winrt::check_hresult(access->GetInterface(
                __uuidof(ID3D11Texture2D), frameTexture.put_void()));

            RECT monitorRect = g_monitorRects[monitor];
            for (auto& entry : g_surfaces) {
                Surface& glass = entry.second;
                if (MonitorFromWindow(glass.target, MONITOR_DEFAULTTONEAREST) ==
                        monitor &&
                    IsWindowVisible(glass.glass) &&
                    CopyRegion(glass, frameTexture.get(), monitorRect)) {
                    DrawSurface(glass);
                }
            }
            frame.Close();
        }
    } catch (...) {
    }
    g_callbacks.fetch_sub(1);
}

bool StartCapture(HMONITOR monitor) {
    if (g_sessions.count(monitor)) {
        return true;
    }
    try {
        winrt::com_ptr<ICaptureItemInterop> interop;
        winrt::hstring captureClass(L"Windows.Graphics.Capture.GraphicsCaptureItem");
        winrt::check_hresult(RoGetActivationFactory(
            reinterpret_cast<HSTRING>(winrt::get_abi(captureClass)),
            kIID_CaptureItemInterop, interop.put_void()));
        void* rawItem = nullptr;
        winrt::check_hresult(interop->CreateForMonitor(
            monitor, kIID_GraphicsCaptureItem, &rawItem));
        auto item = capture::GraphicsCaptureItem{rawItem,
                                                 winrt::take_ownership_from_abi};
        auto pool = capture::Direct3D11CaptureFramePool::CreateFreeThreaded(
            g_captureDevice, directx::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            2, item.Size());
        auto token = pool.FrameArrived(
            [monitor](capture::Direct3D11CaptureFramePool const& sender,
                      winrt::Windows::Foundation::IInspectable const&) {
                OnFrame(monitor, sender);
            });
        auto session = pool.CreateCaptureSession(item);
        try {
            session.IsBorderRequired(false);
        } catch (...) {
        }
        try {
            session.IsCursorCaptureEnabled(false);
        } catch (...) {
        }
        session.StartCapture();

        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(monitor, &info);
        g_captureItems.insert_or_assign(monitor, item);
        g_framePools.insert_or_assign(monitor, pool);
        g_sessions.insert_or_assign(monitor, session);
        g_frameTokens.insert_or_assign(monitor, token);
        g_monitorRects.insert_or_assign(monitor, info.rcMonitor);
        return true;
    } catch (winrt::hresult_error const& error) {
        Wh_Log(L"capture failed hr=0x%08X", error.code().value);
        return false;
    }
}

void StopCaptures() {
    for (auto& entry : g_sessions) {
        try {
            auto pool = g_framePools.find(entry.first);
            auto token = g_frameTokens.find(entry.first);
            if (pool != g_framePools.end() && token != g_frameTokens.end()) {
                pool->second.FrameArrived(token->second);
                pool->second.Close();
            }
            entry.second.Close();
        } catch (...) {
        }
    }
    g_sessions.clear();
    g_framePools.clear();
    g_captureItems.clear();
    g_frameTokens.clear();
    g_monitorRects.clear();
}

bool IsTopmost(HWND hwnd) {
    return (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}

void PlaceGlass(Surface& surface) {
    constexpr UINT kFlags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    bool targetTopmost = IsTopmost(surface.target);
    if (targetTopmost != IsTopmost(surface.glass)) {
        ShowWindow(surface.glass, SW_HIDE);
        SetWindowPos(surface.glass,
                     targetTopmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     kFlags | SWP_NOMOVE | SWP_NOSIZE);
    }

    SetWindowPos(surface.glass, surface.target, surface.rect.left,
                 surface.rect.top, surface.rect.right - surface.rect.left,
                 surface.rect.bottom - surface.rect.top, kFlags);
    if (!IsWindowVisible(surface.glass)) {
        ShowWindow(surface.glass, SW_SHOWNA);
    }
}

bool UpdateSurface(Surface& surface, Settings const& settings) {
    RECT windowRect{};
    if (!GetWindowRect(surface.target, &windowRect)) {
        return false;
    }

    UINT dpi = GetDpiForWindow(surface.target);
    if (!dpi) {
        dpi = 96;
    }
    auto scale = [dpi](int value) { return MulDiv(value, dpi, 96); };

    RECT glassRect = windowRect;
    bool taskbar = ClassIs(surface.target, L"Shell_TrayWnd") ||
                   ClassIs(surface.target, L"Shell_SecondaryTrayWnd");
    if (taskbar) {
        int inset = scale(settings.taskbarInset);
        glassRect.left += inset;
        glassRect.right -= inset;
        glassRect.top += std::max(2, inset / 2);
        glassRect.bottom -= std::max(2, inset / 2);
    }

    int width = glassRect.right - glassRect.left;
    int height = glassRect.bottom - glassRect.top;
    if (width < 32 || height < 24) {
        return false;
    }

    HMONITOR monitor =
        MonitorFromWindow(surface.target, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) {
        return false;
    }

    bool moved = !EqualRect(&surface.rect, &glassRect);
    surface.rect = glassRect;
    surface.monitor = info.rcMonitor;
    surface.radius =
        std::clamp(scale(settings.cornerRadius), 0, std::min(width, height) / 2);
    surface.bezel = std::max(1, scale(settings.bezelWidth));
    surface.refraction = scale(settings.refraction);
    surface.blur = static_cast<float>(scale(settings.blur));
    surface.dispersion = static_cast<float>(scale(settings.dispersion));
    surface.rim = settings.rimHighlight / 100.0f;
    surface.tintArgb = settings.tintArgb;

    int pad = static_cast<int>(std::ceil(surface.blur * 3.0f)) +
              std::abs(surface.refraction) + scale(settings.dispersion) + 2;
    RECT region = glassRect;
    InflateRect(&region, pad, pad);
    if (!IntersectRect(&region, &region, &surface.monitor)) {
        return false;
    }
    if (!EqualRect(&surface.region, &region)) {
        surface.shapeDirty = true;
    }
    surface.region = region;

    if (!EnsureSurfaceSwapChain(surface, width, height)) {
        return false;
    }
    if (moved) {
        surface.shapeDirty = true;
    }

    DWORD targetPid = 0;
    GetWindowThreadProcessId(surface.target, &targetPid);
    bool classic = IsClassicProcess() && targetPid == GetCurrentProcessId();
    if (!surface.backdropCleared) {
        PrepareTargetWindow(surface.target, classic);
        surface.backdropCleared = true;
    } else {
        SetWindowDisplayAffinity(surface.target, WDA_EXCLUDEFROMCAPTURE);
    }
    PlaceGlass(surface);
    return StartCapture(monitor);
}

void DestroySurface(Surface& surface) {
    if (surface.backdropCleared) {
        RestoreTargetWindow(surface.target);
    }
    surface.targetBitmap = nullptr;
    surface.regionBitmap = nullptr;
    surface.regionTexture = nullptr;
    surface.swapChain = nullptr;
    surface.dcompVisual = nullptr;
    surface.dcompTarget = nullptr;
    if (surface.glass) {
        DestroyWindow(surface.glass);
        surface.glass = nullptr;
    }
}

void SyncSurfaces() {
    Settings settings;
    {
        std::lock_guard lock(g_mutex);
        settings = g_settings;
    }

    std::vector<HWND> targets;
    CollectTargets(targets);

    std::lock_guard lock(g_mutex);
    if (!CreateDevices()) {
        return;
    }

    for (auto it = g_surfaces.begin(); it != g_surfaces.end();) {
        bool keep = std::find(targets.begin(), targets.end(), it->first) !=
                        targets.end() &&
                    IsUsableWindow(it->first);
        if (!keep) {
            DestroySurface(it->second);
            it = g_surfaces.erase(it);
        } else {
            ++it;
        }
    }

    for (HWND target : targets) {
        Surface& surface = g_surfaces[target];
        if (!surface.glass) {
            surface.target = target;
            surface.glass = CreateGlassWindow();
            surface.shapeDirty = true;
        }
        if (surface.glass) {
            UpdateSurface(surface, settings);
        }
    }
}

LRESULT CALLBACK GlassWndProc(HWND hwnd, UINT message, WPARAM wParam,
                              LPARAM lParam) {
    if (message == WM_NCHITTEST) {
        return HTTRANSPARENT;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT CALLBACK MessageWndProc(HWND hwnd, UINT message, WPARAM wParam,
                                LPARAM lParam) {
    if (message == WM_TIMER && wParam == kTimerId) {
        SyncSurfaces();
        return 0;
    }
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void ThreadMain() {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
    }

    try {
        auto access = capture::GraphicsCaptureAccess::RequestAccessAsync(
            capture::GraphicsCaptureAccessKind::Borderless);
        access.wait_for(std::chrono::seconds(4));
    } catch (...) {
    }

    g_setWindowCompositionAttribute =
        reinterpret_cast<SetWindowCompositionAttribute_t>(GetProcAddress(
            GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));

    ImmDisableIME(GetCurrentThreadId());
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&GlassWndProc), &g_instance);

    WNDCLASSEXW glassClass{sizeof(glassClass)};
    glassClass.lpfnWndProc = GlassWndProc;
    glassClass.hInstance = g_instance;
    glassClass.lpszClassName = kGlassClass;
    RegisterClassExW(&glassClass);

    WNDCLASSEXW messageClass{sizeof(messageClass)};
    messageClass.lpfnWndProc = MessageWndProc;
    messageClass.hInstance = g_instance;
    messageClass.lpszClassName = kHostClass;
    RegisterClassExW(&messageClass);

    g_messageWindow = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"", WS_POPUP,
                                      0, 0, 0, 0, nullptr, nullptr, g_instance,
                                      nullptr);
    if (g_messageWindow) {
        SetTimer(g_messageWindow, kTimerId, kTimerIntervalMs, nullptr);
        MSG message;
        while (!g_stop && GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    {
        std::lock_guard lock(g_mutex);
        for (auto& entry : g_surfaces) {
            DestroySurface(entry.second);
        }
        g_surfaces.clear();
        StopCaptures();
    }

    for (int i = 0; i < 200 && g_callbacks.load() > 0; ++i) {
        Sleep(10);
    }

    UnregisterClassW(kGlassClass, g_instance);
    UnregisterClassW(kHostClass, g_instance);
    try {
        winrt::uninit_apartment();
    } catch (...) {
    }
}

// Built-in XAML styling, dark menus, and backdrop hooks for Dark Liquid Glass.

#ifndef __IVisualTreeServiceCallback_INTERFACE_DEFINED__
#define E_UNKNOWNTYPE MAKE_HRESULT(SEVERITY_ERROR, FACILITY_XAML, 40L)
_Check_return_ HRESULT InitializeXamlDiagnosticsEx(
    _In_ LPCWSTR endPointName, _In_ DWORD pid, _In_ LPCWSTR wszDllXamlDiagnostics,
    _In_ LPCWSTR wszTAPDllName, _In_ CLSID tapClsid,
    _In_ LPCWSTR wszInitializationData);
typedef MIDL_uhyper InstanceHandle;

typedef enum VisualMutationType { Add = 0, Remove = 1 } VisualMutationType;

typedef struct SourceInfo {
    BSTR FileName;
    unsigned int LineNumber;
    unsigned int ColumnNumber;
    unsigned int CharPosition;
    BSTR Hash;
} SourceInfo;

typedef struct ParentChildRelation {
    InstanceHandle Parent;
    InstanceHandle Child;
    unsigned int ChildIndex;
} ParentChildRelation;

typedef struct VisualElement {
    InstanceHandle Handle;
    SourceInfo SrcInfo;
    BSTR Type;
    BSTR Name;
    unsigned int NumChildren;
} VisualElement;

typedef enum VisualElementState {
    ErrorResolved = 0,
    ErrorResourceNotFound = 1,
    ErrorInvalidResource = 2
} VisualElementState;

typedef interface IVisualTreeServiceCallback IVisualTreeServiceCallback;
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(IVisualTreeServiceCallback, 0xAA7A8931, 0x80E4, 0x4FEC, 0x8F, 0x3B, 0x55, 0x3F, 0x87, 0xB4, 0x96, 0x6E)
#endif
MIDL_INTERFACE("AA7A8931-80E4-4FEC-8F3B-553F87B4966E")
IVisualTreeServiceCallback : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnVisualTreeChange(
        ParentChildRelation relation, VisualElement element,
        VisualMutationType mutationType) = 0;
};

typedef interface IVisualTreeServiceCallback2 IVisualTreeServiceCallback2;
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(IVisualTreeServiceCallback2, 0xBAD9EB88, 0xAE77, 0x4397, 0xB9, 0x48, 0x5F, 0xA2, 0xDB, 0x0A, 0x19, 0xEA)
#endif
MIDL_INTERFACE("BAD9EB88-AE77-4397-B948-5FA2DB0A19EA")
IVisualTreeServiceCallback2 : public IVisualTreeServiceCallback {
    virtual HRESULT STDMETHODCALLTYPE OnElementStateChanged(
        InstanceHandle element, VisualElementState elementState,
        LPCWSTR context) = 0;
};

typedef interface IVisualTreeService IVisualTreeService;
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(IVisualTreeService, 0xA593B11A, 0xD17F, 0x48BB, 0x8F, 0x66, 0x83, 0x91, 0x07, 0x31, 0xC8, 0xA5)
#endif
MIDL_INTERFACE("A593B11A-D17F-48BB-8F66-83910731C8A5")
IVisualTreeService : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE AdviseVisualTreeChange(
        IVisualTreeServiceCallback* pCallback) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnadviseVisualTreeChange(
        IVisualTreeServiceCallback* pCallback) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetEnums(unsigned int* pCount,
                                               void** ppEnums) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInstance(BSTR typeName, BSTR value,
                                                     InstanceHandle* pInstanceHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValuesChain(
        InstanceHandle instanceHandle, unsigned int* pSourceCount,
        void** ppPropertySources, unsigned int* pPropertyCount,
        void** ppPropertyValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProperty(InstanceHandle instanceHandle,
                                                  InstanceHandle value,
                                                  unsigned int propertyIndex) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearProperty(InstanceHandle instanceHandle,
                                                    unsigned int propertyIndex) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCollectionCount(
        InstanceHandle instanceHandle, unsigned int* pCollectionSize) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCollectionElements(
        InstanceHandle instanceHandle, unsigned int startIndex,
        unsigned int* pElementCount, void** ppElementValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE AddChild(InstanceHandle parent,
                                               InstanceHandle child,
                                               unsigned int index) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveChild(InstanceHandle parent,
                                                  unsigned int index) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearChildren(InstanceHandle parent) = 0;
};

typedef interface IXamlDiagnostics IXamlDiagnostics;
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(IXamlDiagnostics, 0x18C9E2B6, 0x3F43, 0x4116, 0x9F, 0x2B, 0xFF, 0x93, 0x5D, 0x77, 0x70, 0xD2)
#endif
MIDL_INTERFACE("18C9E2B6-3F43-4116-9F2B-FF935D7770D2")
IXamlDiagnostics : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetDispatcher(IInspectable** ppDispatcher) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiLayer(IInspectable** ppLayer) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetApplication(IInspectable** ppApplication) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIInspectableFromHandle(
        InstanceHandle instanceHandle, IInspectable** ppInstance) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetHandleFromIInspectable(
        IInspectable* pInstance, InstanceHandle* pHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE HitTest(RECT rect, unsigned int* pCount,
                                              InstanceHandle** ppInstanceHandles) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterInstance(
        IInspectable* pInstance, InstanceHandle* pInstanceHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInitializationData(
        BSTR* pInitializationData) = 0;
};
#endif

static constexpr CLSID kClsidDarkLiquidGlassTap = {
    0x8f3c1a72, 0x6d4b, 0x4e91, {0x9c, 0x2a, 0x7b, 0x5e, 0x0d, 0x18, 0x46, 0xf1}};

struct StyleRule {
    const wchar_t* processes;
    const wchar_t* target;
    const wchar_t* styles;
};

static const StyleRule kStyleRules[] = {
    {L"explorer.exe", L"Taskbar.TaskbarFrame", L"RequestedTheme=Dark"},
    {L"explorer.exe", L"Taskbar.TaskbarFrame > Grid#RootGrid", L"Margin=10,4,10,6"},
    {L"explorer.exe",
     L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid",
     L"Background=Transparent;CornerRadius=18"},
    {L"explorer.exe",
     L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid > "
     L"Rectangle#BackgroundFill",
     L"Fill=Transparent"},
    {L"explorer.exe",
     L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid > "
     L"Rectangle#BackgroundStroke",
     L"Visibility=Collapsed"},
    {L"explorer.exe", L"Rectangle#BackgroundStroke", L"Fill=Transparent"},
    {L"explorer.exe",
     L"TextBlock#TimeInnerTextBlock, TextBlock#DateInnerTextBlock, "
     L"SystemTray.TextIconContent > Grid > SystemTray.AdaptiveTextBlock#Base > "
     L"TextBlock",
     L"Foreground=$Text"},
    {L"explorer.exe",
     L"Grid#IconPanel > TextBlock#LabelControl, "
     L"Taskbar.TaskListLabeledButtonPanel > TextBlock#LabelControl",
     L"Foreground=$Text"},
    {L"explorer.exe",
     L"Taskbar.TaskListButtonPanel@CommonStates > Grid > Border#BackgroundElement, "
     L"Taskbar.TaskListButtonPanel@CommonStates > Border#BackgroundElement",
     L"CornerRadius=12;Background@PointerOver=$Hover;Background@Pressed=$Pressed;"
     L"Background@Checked=$Chip;Background@CheckedPointerOver=$Pressed"},
    {L"explorer.exe",
     L"SystemTray.NotifyIconView > Grid#ContainerGrid > "
     L"ContentPresenter#ContentPresenter > Grid#ContentGrid > "
     L"SystemTray.NotifyIconView#NotifyItemIcon",
     L"CornerRadius=10"},
    {L"explorer.exe", L"Border#TaskbarSearchBackground",
     L"Background=$Chip;BorderThickness=0;CornerRadius=12"},
    {L"explorer.exe", L"Windows.UI.Xaml.Controls.FlyoutPresenter",
     L"RequestedTheme=Dark;Background=Transparent;BorderThickness=0;CornerRadius="
     L"18"},
    {L"explorer.exe", L"MenuFlyoutPresenter",
     L"RequestedTheme=Dark;CornerRadius=14"},
    {L"explorer.exe", L"MenuFlyoutPresenter > Border",
     L"Background=Transparent;BorderThickness=0;CornerRadius=14"},
    {L"explorer.exe",
     L"Taskbar.TaskbarBackground#HoverFlyoutBackgroundControl > Grid > "
     L"Rectangle#BackgroundFill",
     L"Fill=Transparent"},
    {L"explorer.exe",
     L"Taskbar.TaskbarBackground#HoverFlyoutBackgroundControl > Grid > "
     L"Rectangle#BackgroundStroke",
     L"Fill=Transparent"},
    {L"explorer.exe", L"Border#OverflowFlyoutBackgroundBorder",
     L"Background=Transparent;BorderThickness=0;CornerRadius=18"},
    {L"explorer.exe",
     L"WindowsInternal.ComposableShell.Experiences.Switcher.AltTab > "
     L"Grid#ModalRootGrid > Border#BackgroundElement",
     L"Background=Transparent;BorderThickness=0"},
    {L"explorer.exe",
     L"WindowsInternal.ComposableShell.Experiences.Switcher.AltTab > "
     L"Grid#ModalRootGrid > Border#BackgroundElement > "
     L"WindowsInternal.ComposableShell.Experiences.Switcher.SwitchItemList",
     L"RequestedTheme=Dark;Background=Transparent;BorderThickness=0;CornerRadius="
     L"18"},
    {L"explorer.exe", L"Windows.UI.Xaml.Controls.Border#BackgroundDimmingLayer",
     L"Background=#66000000"},
    {L"explorer.exe", L"Border#VirtualDesktopBarBackground",
     L"Background=Transparent;BorderThickness=0;CornerRadius=18"},
    {L"explorer.exe",
     L"WindowsInternal.ComposableShell.Experiences.Switcher."
     L"VirtualDesktopBarElement > Grid#GridElement > "
     L"Border#VirtualDesktopSwitcherBackground",
     L"Background=$Chip;CornerRadius=12"},
    {L"explorer.exe", L"Windows.UI.Xaml.Controls.Border#SnapPickerBorder",
     L"RequestedTheme=Dark;Background=Transparent;BorderThickness=0;CornerRadius="
     L"18"},
    {L"explorer.exe", L"Windows.UI.Xaml.Controls.Grid#ConfirmatorMainGrid",
     L"RequestedTheme=Dark;Background=Transparent;CornerRadius=18;BorderThickness="
     L"0"},
    {L"explorer.exe", L"Windows.UI.Xaml.Controls.TextBlock#volumeLevelText",
     L"Foreground=$Text"},
    {L"explorer.exe",
     L"Grid#IconPanel@RunningIndicatorStates > Rectangle#RunningIndicator, "
     L"Taskbar.TaskListLabeledButtonPanel@RunningIndicatorStates > "
     L"Rectangle#RunningIndicator",
     L"Fill=#F5F5F7;RadiusX=2;RadiusY=2"},

    {L"explorer.exe",
     L"Grid#DetailsViewControlRootGrid, Grid#HomeViewRootGrid, "
     L"FileExplorerExtensions.GalleryViewControl#GalleryViewControl > Grid, "
     L"FileExplorerExtensions.GalleryViewControl#GalleryViewControl > Grid > "
     L"Grid#GalleryRootGrid, StackPanel#DetailsViewThumbnail > Grid",
     L"Background=Transparent"},
    {L"explorer.exe",
     L"CommandBar#FileExplorerCommandBar, CommandBar#FileExplorerSecondaryCommandBar",
     L"Background=Transparent"},
    {L"explorer.exe",
     L"FileExplorerExtensions.CommandBarControl_Wave1 > Grid, "
     L"Grid#CommandBarControlRootGrid, Grid#NavigationBarControlGrid",
     L"Background=Transparent;BorderThickness=0"},
    {L"explorer.exe", L"Grid#PART_LayoutRoot",
     L"Background=$Chip;CornerRadius=12;BorderThickness=0"},
    {L"explorer.exe",
     L"AutoSuggestBox#FileExplorerSearchBox > Grid#LayoutRoot > TextBox > "
     L"Grid@CommonStates > Border#BorderElement",
     L"Background=$Chip;CornerRadius=12;BorderThickness=0;Foreground=$Text"},
    {L"explorer.exe", L"TabViewItem > Grid#LayoutRoot > Canvas",
     L"Visibility=Collapsed"},
    {L"explorer.exe", L"TabViewItem > Grid#LayoutRoot > Grid#TabContainer",
     L"Background=Transparent;BorderThickness=0"},
    {L"explorer.exe", L"TabViewItem > Grid#LayoutRoot",
     L"CornerRadius=12;BorderThickness=0"},
    {L"explorer.exe", L"TabViewItem > Grid#LayoutRoot@CommonStates",
     L"Background@Selected=$Selected;Background@PointerOverSelected=$Selected;"
     L"Background@Normal=Transparent;Background@PointerOver=$Hover"},
    {L"explorer.exe",
     L"Grid#TabContainer > ContentPresenter > StackPanel > TextBlock",
     L"Foreground=$Text"},
    {L"explorer.exe", L"Grid#TabContainerGrid > Border > Button#AddButton",
     L"Background=$Chip;CornerRadius=10;BorderThickness=0"},
    {L"explorer.exe",
     L"Microsoft.UI.Xaml.Controls.AppBarButton, "
     L"Microsoft.UI.Xaml.Controls.AppBarToggleButton",
     L"Background=Transparent;CornerRadius=10;BorderThickness=0"},
    {L"explorer.exe",
     L"CommandBarOverflowPresenter#SecondaryItemsControl > Grid#LayoutRoot, "
     L"Microsoft.UI.Xaml.Controls.Grid#OuterOverflowContentRootV2",
     L"Background=Transparent;BorderThickness=0;CornerRadius=14"},
    {L"explorer.exe",
     L"Microsoft.UI.Xaml.Controls.Primitives.CommandBarFlyoutCommandBar > "
     L"Grid#LayoutRoot > Grid#OuterContentRoot",
     L"Background=Transparent;BorderThickness=0;CornerRadius=14"},
    {L"explorer.exe", L"ToolTip > ContentPresenter",
     L"Background=$Chip;Foreground=$Text;CornerRadius=10"},

    {L"startmenuexperiencehost.exe,searchhost.exe", L"Grid",
     L"RequestedTheme=Dark"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"Border#AcrylicBorder",
     L"Background=Transparent;BorderThickness=0;CornerRadius=18"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"Border#AcrylicOverlay",
     L"Visibility=Collapsed"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"Border#LayerBorder, Border#AccentLayerBorder", L"Visibility=Collapsed"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"Border#AppBorder, Border#AccentAppBorder",
     L"Background=Transparent;BorderThickness=0;CornerRadius=18"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"Border#dropshadow, Border#StartDropShadow, Border#RootGridDropShadow, "
     L"Border#DropShadow",
     L"CornerRadius=18"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"StartMenu.StartMenuCompanion#RightCompanion > Grid#CompanionRoot > "
     L"Border#AcrylicBorder",
     L"Background=Transparent;BorderThickness=0;CornerRadius=18"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"MenuFlyoutPresenter > Border",
     L"Background=Transparent;BorderThickness=0;CornerRadius=14"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"StartMenu.SearchBoxToggleButton > Grid > Border#BorderElement, "
     L"StartDocked.SearchBoxToggleButton#StartMenuSearchBox > Grid > "
     L"Border#BorderElement, StartDocked.SearchBoxToggleButton > Grid > "
     L"Border#BorderElement",
     L"Background=$Chip;BorderThickness=0;CornerRadius=12"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"Border#TaskbarSearchBackground",
     L"Background=$Chip;BorderThickness=0;CornerRadius=12"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"Cortana.UI.Views.CortanaRichSearchBox#SearchTextBox, "
     L"TextBlock#PlaceholderTextContentPresenter",
     L"Foreground=$Text"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"Button#ShowAllAppsButton > ContentPresenter@CommonStates, "
     L"Button#CloseAllAppsButton > ContentPresenter@CommonStates",
     L"Background@Normal=$Chip;Background@PointerOver=$Hover;BorderThickness=0;"
     L"CornerRadius=12"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"StartDocked.NavigationPaneButton#UserTileButton > Grid@CommonStates > "
     L"Border, StartDocked.AppListViewItem > Grid@CommonStates > Border, "
     L"StartDocked.NavigationPaneButton#PowerButton > Grid@CommonStates > Border, "
     L"StartDocked.AllAppsGridListViewItem > Grid@CommonStates > Border",
     L"Background@PointerOver=$Hover;BorderThickness=0;CornerRadius=12"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"Border#ContentBorder@CommonStates > Grid#DroppedFlickerWorkaroundWrapper > "
     L"Border",
     L"Background@PointerOver=$Hover;BorderThickness=0;CornerRadius=12"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"StartMenu.FolderModal > Grid > Border",
     L"Background=Transparent;BorderThickness=0;CornerRadius=16"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"AccountControl.View.AccountControlFlyout > Grid",
     L"Background=Transparent;BorderThickness=0;CornerRadius=16"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"ToolTip > ContentPresenter#LayoutRoot",
     L"Background=$Chip;BorderThickness=0;CornerRadius=10"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"TextBlock",
     L"Foreground=$Text"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"FontIcon > Grid > TextBlock",
     L"Foreground=$Text"},
    {L"startmenuexperiencehost.exe,searchhost.exe", L"Grid#WebViewGrid",
     L"Background=Transparent"},
    {L"startmenuexperiencehost.exe,searchhost.exe",
     L"WebView2Standalone.Controls.WebView2, Microsoft.UI.Xaml.Controls.WebView2",
     L"Background=Transparent"},

    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Grid#NotificationCenterGrid",
     L"RequestedTheme=Dark;CornerRadius=18;BorderThickness=0;Background="
     L"Transparent"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Grid#CalendarCenterGrid",
     L"RequestedTheme=Dark;CornerRadius=18;BorderThickness=0;Background="
     L"Transparent"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Grid#ControlCenterRegion",
     L"RequestedTheme=Dark;CornerRadius=18;BorderThickness=0;Background="
     L"Transparent"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Grid#MediaTransportControlsRegion",
     L"CornerRadius=14;BorderThickness=0;Background=$Chip"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Border#ToastBackgroundBorder, Border#ToastBackgroundBorder2",
     L"RequestedTheme=Dark;BorderThickness=0;CornerRadius=16;Background="
     L"Transparent"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Border#JumpListRestyledAcrylic",
     L"Background=Transparent;BorderThickness=0;CornerRadius=16"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"Border#ItemOpaquePlating",
     L"Background=$Chip;BorderThickness=0;CornerRadius=14"},
    {L"shellexperiencehost.exe,shellhost.exe,explorer.exe",
     L"ControlCenter.PaginatedToggleButton > ContentPresenter#ContentPresenter",
     L"CornerRadius=14;Background=$Chip;BorderThickness=0"},
    {L"shellexperiencehost.exe,shellhost.exe", L"TextBlock", L"Foreground=$Text"},

    {L"systemsettings.exe", L"Grid#PaneRoot",
     L"RequestedTheme=Dark;Background=Transparent;BorderThickness=0"},
    {L"systemsettings.exe", L"Grid#TitleBar, Border#TitleBarBackground",
     L"Background=Transparent"},
    {L"systemsettings.exe", L"SplitView#RootSplitView",
     L"PaneBorderThickness=0;BorderThickness=0"},
    {L"systemsettings.exe",
     L"SplitView#RootSplitView > Grid > Grid#ContentRoot, SplitView#RootSplitView "
     L"> Grid > Grid#ContentRoot > Border > Grid#ContentGrid, Grid#ContentRoot, "
     L"Frame#PermanentNavRootFrame",
     L"RequestedTheme=Dark;Background=Transparent;BorderThickness=0"},
    {L"systemsettings.exe",
     L"SystemSettings.View.SettingsExpander > Grid > "
     L"SystemSettings.View.ExpanderToggleButton#ContainerButton > "
     L"ContentPresenter#ContentPresenter",
     L"Background=$Chip;BorderThickness=0;CornerRadius=12"},
    {L"systemsettings.exe",
     L"SystemSettings.View.SettingsExpander > Grid > "
     L"ContentPresenter#RevealedContent",
     L"Background=$Chip;CornerRadius=12"},
    {L"systemsettings.exe",
     L"TextBox#CommandSearchTextBox, TextBox#CommandSearchTextBox > Grid > "
     L"Border#BorderElement",
     L"Background=$Chip;BorderThickness=0;CornerRadius=12;Foreground=$Text"},
    {L"systemsettings.exe", L"Border#PopupBorder, MenuFlyoutPresenter",
     L"RequestedTheme=Dark;Background=Transparent;BorderThickness=0;CornerRadius="
     L"14"},
};

struct StateWatch {
    winrt::Windows::Foundation::IInspectable group;
    winrt::event_token token{};
    bool mux = false;
};

struct ElementInfo {
    InstanceHandle parent = 0;
    std::wstring type;
    std::wstring name;
    std::vector<StateWatch> watches;
    bool watchingState = false;
};

std::recursive_mutex g_styleMutex;
std::unordered_map<InstanceHandle, ElementInfo> g_elements;
std::unordered_map<InstanceHandle, winrt::Windows::Foundation::IInspectable>
    g_inspectables;
std::thread g_styleThread;
std::atomic<bool> g_uwpTapReady{false};
std::atomic<bool> g_winuiTapReady{false};
std::atomic<bool> g_inInjectTap{false};

using SetPreferredAppMode_t = int(WINAPI*)(int);
using FlushMenuThemes_t = void(WINAPI*)();
SetPreferredAppMode_t g_setPreferredAppMode = nullptr;
FlushMenuThemes_t g_flushMenuThemes = nullptr;

using DwmSetWindowAttribute_t = decltype(&DwmSetWindowAttribute);
DwmSetWindowAttribute_t DwmSetWindowAttribute_Original = nullptr;

std::wstring TrimCopy(std::wstring value) {
    while (!value.empty() && iswspace(value.front())) {
        value.erase(value.begin());
    }
    while (!value.empty() && iswspace(value.back())) {
        value.pop_back();
    }
    return value;
}

std::vector<std::wstring> SplitKeepEmpty(const std::wstring& text, wchar_t sep) {
    std::vector<std::wstring> parts;
    std::wstring current;
    for (wchar_t ch : text) {
        if (ch == sep) {
            parts.push_back(TrimCopy(current));
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    parts.push_back(TrimCopy(current));
    return parts;
}

std::wstring ExpandConstants(std::wstring value) {
    const std::pair<const wchar_t*, const wchar_t*> constants[] = {
        {L"$Chip", L"#28FFFFFF"},     {L"$Hover", L"#1FFFFFFF"},
        {L"$Pressed", L"#33FFFFFF"},  {L"$Selected", L"#33FFFFFF"},
        {L"$Text", L"#F5F5F7"},       {L"$Muted", L"#A1A1A6"},
    };
    for (const auto& item : constants) {
        size_t pos = 0;
        while ((pos = value.find(item.first, pos)) != std::wstring::npos) {
            value.replace(pos, wcslen(item.first), item.second);
            pos += wcslen(item.second);
        }
    }
    return value;
}

bool ProcessListContains(const wchar_t* processes) {
    if (!processes || !*processes) {
        return true;
    }
    std::wstring list = processes;
    for (auto& part : SplitKeepEmpty(list, L',')) {
        if (_wcsicmp(part.c_str(), g_processName.c_str()) == 0) {
            return true;
        }
    }
    return false;
}

bool TypeMatches(const std::wstring& actual, const std::wstring& wanted) {
    if (wanted.empty()) {
        return true;
    }
    if (_wcsicmp(actual.c_str(), wanted.c_str()) == 0) {
        return true;
    }
    if (actual.size() > wanted.size() + 1 &&
        actual[actual.size() - wanted.size() - 1] == L'.' &&
        _wcsicmp(actual.c_str() + actual.size() - wanted.size(),
                 wanted.c_str()) == 0) {
        return true;
    }
    return false;
}

struct TargetSegment {
    std::wstring type;
    std::wstring name;
    std::wstring stateGroup;
};

TargetSegment ParseSegment(std::wstring text) {
    TargetSegment segment;
    size_t at = text.find(L'@');
    if (at != std::wstring::npos) {
        segment.stateGroup = text.substr(at + 1);
        text.resize(at);
    }
    size_t hash = text.find(L'#');
    if (hash != std::wstring::npos) {
        segment.type = text.substr(0, hash);
        segment.name = text.substr(hash + 1);
    } else {
        segment.type = text;
    }
    return segment;
}

bool SegmentMatches(const ElementInfo& info, const TargetSegment& segment) {
    if (!segment.name.empty() &&
        _wcsicmp(info.name.c_str(), segment.name.c_str()) != 0) {
        return false;
    }
    return TypeMatches(info.type, segment.type);
}

bool MatchTargetChain(InstanceHandle handle, const std::wstring& target,
                      InstanceHandle* stateHost) {
    auto alternatives = SplitKeepEmpty(target, L',');
    for (const auto& alternative : alternatives) {
        auto parts = SplitKeepEmpty(alternative, L'>');
        InstanceHandle current = handle;
        bool matched = true;
        InstanceHandle foundStateHost = 0;
        for (int i = static_cast<int>(parts.size()) - 1; i >= 0; --i) {
            auto it = g_elements.find(current);
            if (it == g_elements.end()) {
                matched = false;
                break;
            }
            TargetSegment segment = ParseSegment(parts[i]);
            if (!SegmentMatches(it->second, segment)) {
                matched = false;
                break;
            }
            if (!segment.stateGroup.empty()) {
                foundStateHost = current;
            }
            if (i > 0) {
                current = it->second.parent;
                if (!current) {
                    matched = false;
                    break;
                }
            }
        }
        if (matched) {
            if (stateHost) {
                *stateHost = foundStateHost;
            }
            return true;
        }
    }
    return false;
}

winrt::Windows::UI::Color ParseUiColor(const std::wstring& text) {
    std::wstring value = text;
    if (!value.empty() && value[0] == L'#') {
        value.erase(value.begin());
    }
    unsigned int raw = 0;
    if (value.size() == 6) {
        raw = 0xFF000000u | wcstoul(value.c_str(), nullptr, 16);
    } else {
        raw = wcstoul(value.c_str(), nullptr, 16);
    }
    return winrt::Windows::UI::Color{
        static_cast<uint8_t>((raw >> 24) & 0xFF),
        static_cast<uint8_t>((raw >> 16) & 0xFF),
        static_cast<uint8_t>((raw >> 8) & 0xFF),
        static_cast<uint8_t>(raw & 0xFF)};
}

winrt::Windows::UI::Color ParseMuxColor(const std::wstring& text) {
    return ParseUiColor(text);
}

std::wstring BrushColorText(std::wstring value) {
    value = ExpandConstants(TrimCopy(value));
    if (_wcsicmp(value.c_str(), L"Transparent") == 0) {
        return L"#00000000";
    }
    size_t color = value.find(L"Color=");
    if (color != std::wstring::npos) {
        size_t start = value.find(L'#', color);
        size_t end = value.find_first_of(L"\"' >", start);
        if (start != std::wstring::npos) {
            return value.substr(start, end == std::wstring::npos ? std::wstring::npos
                                                                 : end - start);
        }
    }
    return value;
}

winrt::Windows::UI::Xaml::Media::Brush MakeWuxBrush(const std::wstring& value) {
    std::wstring color = BrushColorText(value);
    if (color == L"#00000000") {
        return winrt::Windows::UI::Xaml::Media::SolidColorBrush(
            winrt::Windows::UI::Colors::Transparent());
    }
    return winrt::Windows::UI::Xaml::Media::SolidColorBrush(ParseUiColor(color));
}

winrt::Microsoft::UI::Xaml::Media::Brush MakeMuxBrush(const std::wstring& value) {
    std::wstring color = BrushColorText(value);
    if (color == L"#00000000") {
        return winrt::Microsoft::UI::Xaml::Media::SolidColorBrush(
            winrt::Windows::UI::Colors::Transparent());
    }
    return winrt::Microsoft::UI::Xaml::Media::SolidColorBrush(ParseMuxColor(color));
}

winrt::Windows::UI::Xaml::Thickness ParseWuxThickness(const std::wstring& text) {
    auto parts = SplitKeepEmpty(text, L',');
    double v[4] = {0, 0, 0, 0};
    if (parts.size() == 1) {
        v[0] = v[1] = v[2] = v[3] = wcstod(parts[0].c_str(), nullptr);
    } else if (parts.size() == 2) {
        v[0] = v[2] = wcstod(parts[0].c_str(), nullptr);
        v[1] = v[3] = wcstod(parts[1].c_str(), nullptr);
    } else if (parts.size() >= 4) {
        for (int i = 0; i < 4; ++i) {
            v[i] = wcstod(parts[i].c_str(), nullptr);
        }
    }
    return {v[0], v[1], v[2], v[3]};
}

winrt::Microsoft::UI::Xaml::Thickness ParseMuxThickness(const std::wstring& text) {
    auto t = ParseWuxThickness(text);
    return {t.Left, t.Top, t.Right, t.Bottom};
}

winrt::Windows::UI::Xaml::CornerRadius ParseWuxRadius(const std::wstring& text) {
    double radius = wcstod(text.c_str(), nullptr);
    return {radius, radius, radius, radius};
}

winrt::Microsoft::UI::Xaml::CornerRadius ParseMuxRadius(const std::wstring& text) {
    double radius = wcstod(text.c_str(), nullptr);
    return {radius, radius, radius, radius};
}

void ApplyProperty(winrt::Windows::Foundation::IInspectable const& inspectable,
                   const std::wstring& property, const std::wstring& rawValue) {
    std::wstring value = ExpandConstants(rawValue);
    try {
        if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::FrameworkElement>()) {
            if (property == L"RequestedTheme") {
                mux.RequestedTheme(value == L"Dark"
                                       ? winrt::Microsoft::UI::Xaml::ElementTheme::Dark
                                       : winrt::Microsoft::UI::Xaml::ElementTheme::Light);
            } else if (property == L"Visibility") {
                mux.Visibility(value == L"Collapsed"
                                   ? winrt::Microsoft::UI::Xaml::Visibility::Collapsed
                                   : winrt::Microsoft::UI::Xaml::Visibility::Visible);
            } else if (property == L"Margin") {
                mux.Margin(ParseMuxThickness(value));
            }
        }
        if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::FrameworkElement>()) {
            if (property == L"RequestedTheme") {
                wux.RequestedTheme(value == L"Dark"
                                       ? winrt::Windows::UI::Xaml::ElementTheme::Dark
                                       : winrt::Windows::UI::Xaml::ElementTheme::Light);
            } else if (property == L"Visibility") {
                wux.Visibility(value == L"Collapsed"
                                   ? winrt::Windows::UI::Xaml::Visibility::Collapsed
                                   : winrt::Windows::UI::Xaml::Visibility::Visible);
            } else if (property == L"Margin") {
                wux.Margin(ParseWuxThickness(value));
            }
        }

        if (property == L"Background") {
            if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Panel>()) {
                mux.Background(MakeMuxBrush(value));
            } else if (auto muxb =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Border>()) {
                muxb.Background(MakeMuxBrush(value));
            } else if (auto muxc =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Control>()) {
                muxc.Background(MakeMuxBrush(value));
            } else if (auto muxp = inspectable.try_as<
                           winrt::Microsoft::UI::Xaml::Controls::ContentPresenter>()) {
                muxp.Background(MakeMuxBrush(value));
            }
            if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Panel>()) {
                wux.Background(MakeWuxBrush(value));
            } else if (auto wuxb =
                           inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Border>()) {
                wuxb.Background(MakeWuxBrush(value));
            } else if (auto wuxc =
                           inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Control>()) {
                wuxc.Background(MakeWuxBrush(value));
            } else if (auto wuxp = inspectable.try_as<
                           winrt::Windows::UI::Xaml::Controls::ContentPresenter>()) {
                wuxp.Background(MakeWuxBrush(value));
            }
        } else if (property == L"Fill") {
            if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::Shapes::Shape>()) {
                mux.Fill(MakeMuxBrush(value));
            }
            if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::Shapes::Shape>()) {
                wux.Fill(MakeWuxBrush(value));
            }
        } else if (property == L"Foreground") {
            if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::TextBlock>()) {
                mux.Foreground(MakeMuxBrush(value));
            } else if (auto muxc =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Control>()) {
                muxc.Foreground(MakeMuxBrush(value));
            } else if (auto muxp = inspectable.try_as<
                           winrt::Microsoft::UI::Xaml::Controls::ContentPresenter>()) {
                muxp.Foreground(MakeMuxBrush(value));
            }
            if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::Controls::TextBlock>()) {
                wux.Foreground(MakeWuxBrush(value));
            } else if (auto wuxc =
                           inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Control>()) {
                wuxc.Foreground(MakeWuxBrush(value));
            } else if (auto wuxp = inspectable.try_as<
                           winrt::Windows::UI::Xaml::Controls::ContentPresenter>()) {
                wuxp.Foreground(MakeWuxBrush(value));
            }
        } else if (property == L"CornerRadius") {
            if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Border>()) {
                mux.CornerRadius(ParseMuxRadius(value));
            } else if (auto muxc =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Control>()) {
                muxc.CornerRadius(ParseMuxRadius(value));
            } else if (auto muxg =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Grid>()) {
                muxg.CornerRadius(ParseMuxRadius(value));
            }
            if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Border>()) {
                wux.CornerRadius(ParseWuxRadius(value));
            } else if (auto wuxc =
                           inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Control>()) {
                wuxc.CornerRadius(ParseWuxRadius(value));
            } else if (auto wuxg =
                           inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Grid>()) {
                wuxg.CornerRadius(ParseWuxRadius(value));
            }
        } else if (property == L"BorderThickness") {
            if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Border>()) {
                mux.BorderThickness(ParseMuxThickness(value));
            } else if (auto muxc =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Control>()) {
                muxc.BorderThickness(ParseMuxThickness(value));
            } else if (auto muxg =
                           inspectable.try_as<winrt::Microsoft::UI::Xaml::Controls::Grid>()) {
                muxg.BorderThickness(ParseMuxThickness(value));
            }
            if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Border>()) {
                wux.BorderThickness(ParseWuxThickness(value));
            } else if (auto wuxc =
                           inspectable.try_as<winrt::Windows::UI::Xaml::Controls::Control>()) {
                wuxc.BorderThickness(ParseWuxThickness(value));
            }
        } else if (property == L"RadiusX" || property == L"RadiusY") {
            double number = wcstod(value.c_str(), nullptr);
            if (auto mux = inspectable.try_as<
                    winrt::Microsoft::UI::Xaml::Shapes::Rectangle>()) {
                if (property == L"RadiusX") {
                    mux.RadiusX(number);
                } else {
                    mux.RadiusY(number);
                }
            }
            if (auto wux =
                    inspectable.try_as<winrt::Windows::UI::Xaml::Shapes::Rectangle>()) {
                if (property == L"RadiusX") {
                    wux.RadiusX(number);
                } else {
                    wux.RadiusY(number);
                }
            }
        } else if (property == L"PaneBorderThickness") {
            if (auto mux = inspectable.try_as<
                    winrt::Microsoft::UI::Xaml::Controls::SplitView>()) {
                mux.BorderThickness(ParseMuxThickness(value));
            }
            if (auto wux = inspectable.try_as<
                    winrt::Windows::UI::Xaml::Controls::SplitView>()) {
                wux.BorderThickness(ParseWuxThickness(value));
            }
        }
    } catch (...) {
    }
}

std::wstring CurrentVisualState(
    winrt::Windows::Foundation::IInspectable const& inspectable,
    const std::wstring& groupName) {
    try {
        if (auto mux = inspectable.try_as<winrt::Microsoft::UI::Xaml::FrameworkElement>()) {
            auto groups =
                winrt::Microsoft::UI::Xaml::VisualStateManager::GetVisualStateGroups(mux);
            for (uint32_t i = 0; i < groups.Size(); ++i) {
                auto group = groups.GetAt(i);
                if (groupName.empty() || group.Name() == groupName) {
                    if (auto state = group.CurrentState()) {
                        return state.Name().c_str();
                    }
                }
            }
        }
        if (auto wux = inspectable.try_as<winrt::Windows::UI::Xaml::FrameworkElement>()) {
            auto groups =
                winrt::Windows::UI::Xaml::VisualStateManager::GetVisualStateGroups(wux);
            for (uint32_t i = 0; i < groups.Size(); ++i) {
                auto group = groups.GetAt(i);
                if (groupName.empty() || group.Name() == groupName) {
                    if (auto state = group.CurrentState()) {
                        return state.Name().c_str();
                    }
                }
            }
        }
    } catch (...) {
    }
    return {};
}

void ApplyRuleStyles(winrt::Windows::Foundation::IInspectable const& inspectable,
                     const wchar_t* styles, const std::wstring& currentState,
                     bool stateSensitive) {
    for (auto& assignment : SplitKeepEmpty(styles, L';')) {
        size_t eq = assignment.find(L'=');
        if (eq == std::wstring::npos) {
            continue;
        }
        std::wstring property = TrimCopy(assignment.substr(0, eq));
        std::wstring value = TrimCopy(assignment.substr(eq + 1));
        if (!property.empty() && property.back() == L':') {
            property.pop_back();
        }
        size_t at = property.find(L'@');
        std::wstring state;
        if (at != std::wstring::npos) {
            state = property.substr(at + 1);
            property.resize(at);
        }
        if (stateSensitive) {
            if (state.empty()) {
                continue;
            }
            if (_wcsicmp(state.c_str(), currentState.c_str()) != 0) {
                continue;
            }
        } else if (!state.empty()) {
            continue;
        }
        ApplyProperty(inspectable, property, value);
    }
}

void ApplyMatchingRules(InstanceHandle handle,
                        winrt::Windows::Foundation::IInspectable const& inspectable,
                        bool stateOnly = false) {
    for (const auto& rule : kStyleRules) {
        if (!ProcessListContains(rule.processes)) {
            continue;
        }
        InstanceHandle stateHost = 0;
        if (!MatchTargetChain(handle, rule.target, &stateHost)) {
            continue;
        }
        bool hasStateStyles = wcsstr(rule.styles, L"@") != nullptr;
        if (!stateOnly) {
            ApplyRuleStyles(inspectable, rule.styles, L"", false);
        }
        if (hasStateStyles) {
            std::wstring group;
            auto alternatives = SplitKeepEmpty(rule.target, L',');
            for (const auto& alternative : alternatives) {
                for (const auto& part : SplitKeepEmpty(alternative, L'>')) {
                    auto segment = ParseSegment(part);
                    if (!segment.stateGroup.empty()) {
                        group = segment.stateGroup;
                    }
                }
            }
            winrt::Windows::Foundation::IInspectable host = inspectable;
            if (stateHost) {
                auto it = g_inspectables.find(stateHost);
                if (it != g_inspectables.end()) {
                    host = it->second;
                }
            }
            ApplyRuleStyles(inspectable, rule.styles, CurrentVisualState(host, group),
                            true);
        }
    }
}

void ApplySettingsThemeResources() {
    if (g_processName != L"systemsettings.exe") {
        return;
    }
    try {
        auto resources = winrt::Microsoft::UI::Xaml::Application::Current().Resources();
        const wchar_t* keys[] = {
            L"AcrylicTint",
            L"AcrylicFallback",
            L"WindowCaptionBackground",
            L"WindowCaptionBackgroundDisabled",
            L"SolidBackgroundFillColorBase",
            L"SolidBackgroundFillColorSecondary",
            L"LayerFillColorDefault",
            L"ApplicationPageBackgroundThemeBrush",
            L"CardStrokeColorDefault",
            L"MenuFlyoutPresenterBackground",
        };
        auto transparent = MakeMuxBrush(L"#00000000");
        auto chip = MakeMuxBrush(L"#28FFFFFF");
        auto text = MakeMuxBrush(L"#F5F5F7");
        auto muted = MakeMuxBrush(L"#A1A1A6");
        for (auto* key : keys) {
            resources.Insert(winrt::box_value(key), transparent);
        }
        resources.Insert(winrt::box_value(L"CardBackgroundFillColorDefault"), chip);
        resources.Insert(winrt::box_value(L"TextFillColorPrimary"), text);
        resources.Insert(winrt::box_value(L"TextFillColorSecondary"), muted);
    } catch (...) {
    }
}

void ReapplyStateSubtree(InstanceHandle handle) {
    auto inspectable = g_inspectables.find(handle);
    if (inspectable != g_inspectables.end()) {
        ApplyMatchingRules(handle, inspectable->second, true);
    }
    std::vector<InstanceHandle> children;
    for (const auto& entry : g_elements) {
        if (entry.second.parent == handle) {
            children.push_back(entry.first);
        }
    }
    for (InstanceHandle child : children) {
        ReapplyStateSubtree(child);
    }
}

void UnwatchStateChanges(ElementInfo& info) {
    for (const auto& watch : info.watches) {
        try {
            if (watch.mux) {
                if (auto group = watch.group.try_as<
                        winrt::Microsoft::UI::Xaml::VisualStateGroup>()) {
                    group.CurrentStateChanged(watch.token);
                }
            } else if (auto group = watch.group.try_as<
                           winrt::Windows::UI::Xaml::VisualStateGroup>()) {
                group.CurrentStateChanged(watch.token);
            }
        } catch (...) {
        }
    }
    info.watches.clear();
    info.watchingState = false;
}

void WatchStateChanges(InstanceHandle handle,
                       winrt::Windows::Foundation::IInspectable const& inspectable) {
    auto info = g_elements.find(handle);
    if (info == g_elements.end() || info->second.watchingState) {
        return;
    }
    info->second.watchingState = true;
    try {
        if (auto mux = inspectable.try_as<
                winrt::Microsoft::UI::Xaml::FrameworkElement>()) {
            auto groups =
                winrt::Microsoft::UI::Xaml::VisualStateManager::GetVisualStateGroups(
                    mux);
            for (uint32_t i = 0; i < groups.Size(); ++i) {
                auto group = groups.GetAt(i);
                StateWatch watch;
                watch.group = group;
                watch.mux = true;
                watch.token = group.CurrentStateChanged(
                    [handle](winrt::Windows::Foundation::IInspectable const&,
                             winrt::Microsoft::UI::Xaml::VisualStateChangedEventArgs
                                 const&) {
                        if (g_stop) {
                            return;
                        }
                        std::lock_guard lock(g_styleMutex);
                        ReapplyStateSubtree(handle);
                    });
                info->second.watches.push_back(std::move(watch));
            }
        }
        if (auto wux = inspectable.try_as<
                winrt::Windows::UI::Xaml::FrameworkElement>()) {
            auto groups =
                winrt::Windows::UI::Xaml::VisualStateManager::GetVisualStateGroups(
                    wux);
            for (uint32_t i = 0; i < groups.Size(); ++i) {
                auto group = groups.GetAt(i);
                StateWatch watch;
                watch.group = group;
                watch.mux = false;
                watch.token = group.CurrentStateChanged(
                    [handle](winrt::Windows::Foundation::IInspectable const&,
                             winrt::Windows::UI::Xaml::VisualStateChangedEventArgs
                                 const&) {
                        if (g_stop) {
                            return;
                        }
                        std::lock_guard lock(g_styleMutex);
                        ReapplyStateSubtree(handle);
                    });
                info->second.watches.push_back(std::move(watch));
            }
        }
    } catch (...) {
    }
}

class StyleWatcher
    : public winrt::implements<StyleWatcher, IVisualTreeServiceCallback2,
                               winrt::non_agile> {
   public:
    explicit StyleWatcher(winrt::com_ptr<IXamlDiagnostics> diagnostics)
        : diagnostics_(std::move(diagnostics)) {}

    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(
        ParentChildRelation relation, VisualElement element,
        VisualMutationType mutationType) override try {
        if (mutationType == Add) {
            winrt::Windows::Foundation::IInspectable inspectable;
            winrt::check_hresult(diagnostics_->GetIInspectableFromHandle(
                element.Handle,
                reinterpret_cast<::IInspectable**>(winrt::put_abi(inspectable))));
            {
                std::lock_guard lock(g_styleMutex);
                ElementInfo info;
                info.parent = relation.Parent;
                info.type = element.Type ? element.Type : L"";
                info.name = element.Name ? element.Name : L"";
                if (info.name.empty()) {
                    if (auto mux = inspectable.try_as<
                            winrt::Microsoft::UI::Xaml::FrameworkElement>()) {
                        info.name = mux.Name().c_str();
                    } else if (auto wux = inspectable.try_as<
                                   winrt::Windows::UI::Xaml::FrameworkElement>()) {
                        info.name = wux.Name().c_str();
                    }
                }
                g_elements[element.Handle] = std::move(info);
                g_inspectables[element.Handle] = inspectable;
            }
            ApplySettingsThemeResources();
            std::lock_guard lock(g_styleMutex);
            ApplyMatchingRules(element.Handle, inspectable);
            WatchStateChanges(element.Handle, inspectable);
        } else if (mutationType == Remove) {
            std::lock_guard lock(g_styleMutex);
            auto info = g_elements.find(element.Handle);
            if (info != g_elements.end()) {
                UnwatchStateChanges(info->second);
            }
            g_elements.erase(element.Handle);
            g_inspectables.erase(element.Handle);
        }
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }

    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle,
                                                    VisualElementState,
                                                    LPCWSTR) noexcept override {
        return S_OK;
    }

   private:
    winrt::com_ptr<IXamlDiagnostics> diagnostics_;
};

class StyleTap : public winrt::implements<StyleTap, IObjectWithSite, winrt::non_agile> {
   public:
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override try {
        if (service_ && watcher_) {
            service_->UnadviseVisualTreeChange(watcher_.get());
        }
        service_ = nullptr;
        if (site) {
            site->QueryInterface(__uuidof(IVisualTreeService), service_.put_void());
        }
        watcher_ = nullptr;
        if (service_) {
            watcher_ = winrt::make_self<StyleWatcher>(service_.as<IXamlDiagnostics>());
            winrt::check_hresult(service_->AdviseVisualTreeChange(watcher_.get()));
            ApplySettingsThemeResources();
        }
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }

    HRESULT STDMETHODCALLTYPE GetSite(REFIID riid, void** site) noexcept override {
        return service_.as(riid, site);
    }

   private:
    winrt::com_ptr<IVisualTreeService> service_;
    winrt::com_ptr<StyleWatcher> watcher_;
};

template <typename T>
struct StyleFactory : winrt::implements<StyleFactory<T>, IClassFactory, winrt::non_agile> {
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID riid,
                                             void** object) override try {
        if (outer) {
            return CLASS_E_NOAGGREGATION;
        }
        *object = nullptr;
        return winrt::make<T>().as(riid, object);
    } catch (...) {
        return winrt::to_hresult();
    }

    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override { return S_OK; }
};

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdll-attribute-on-redeclaration"

__declspec(dllexport)
STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, LPVOID* object) try {
    if (clsid == kClsidDarkLiquidGlassTap) {
        *object = nullptr;
        return winrt::make<StyleFactory<StyleTap>>().as(riid, object);
    }
    return CLASS_E_CLASSNOTAVAILABLE;
} catch (...) {
    return winrt::to_hresult();
}

__declspec(dllexport)
STDAPI DllCanUnloadNow() {
    return winrt::get_module_lock() ? S_FALSE : S_OK;
}

#pragma clang diagnostic pop

HMODULE CurrentModuleHandle() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&DllGetClassObject), &module);
    return module;
}

bool InjectTapFromModule(HMODULE module, const wchar_t* connectionPrefix,
                         bool enumerate) {
    if (!module) {
        return false;
    }
    WCHAR location[MAX_PATH]{};
    if (!GetModuleFileNameW(CurrentModuleHandle(), location, ARRAYSIZE(location))) {
        return false;
    }
    auto initialize = reinterpret_cast<decltype(&InitializeXamlDiagnosticsEx)>(
        GetProcAddress(module, "InitializeXamlDiagnosticsEx"));
    if (!initialize) {
        return false;
    }
    g_inInjectTap = true;
    HRESULT hr = E_FAIL;
    if (!enumerate) {
        hr = initialize(connectionPrefix, GetCurrentProcessId(), nullptr, location,
                        kClsidDarkLiquidGlassTap, nullptr);
    } else {
        for (int i = 0; i < 64; ++i) {
            WCHAR connection[128]{};
            wsprintfW(connection, L"%s%d", connectionPrefix, i + 1);
            hr = initialize(connection, GetCurrentProcessId(), L"", location,
                            kClsidDarkLiquidGlassTap, nullptr);
            if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
                break;
            }
        }
    }
    g_inInjectTap = false;
    if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
        Wh_Log(L"XAML styling inject failed hr=0x%08X", hr);
    }
    return SUCCEEDED(hr);
}

void TryInjectTaps() {
    if (!g_uwpTapReady) {
        HMODULE wux = GetModuleHandleW(L"Windows.UI.Xaml.dll");
        if (!wux) {
            wux = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr,
                                 LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        if (InjectTapFromModule(wux, L"VisualDiagConnection", true) ||
            InjectTapFromModule(wux, L"VisualDiagConnection1", false)) {
            g_uwpTapReady = true;
            Wh_Log(L"UWP XAML styling connected");
        }
    }
    if (!g_winuiTapReady) {
        HMODULE winui = GetModuleHandleW(L"Microsoft.Internal.FrameworkUdk.dll");
        if (!winui) {
            winui = GetModuleHandleW(L"Microsoft.UI.Xaml.dll");
        }
        if (InjectTapFromModule(winui, L"WinUIVisualDiagConnection", true)) {
            g_winuiTapReady = true;
            Wh_Log(L"WinUI styling connected");
        }
    }
}

void StyleThreadMain() {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
    }
    for (int i = 0; i < 80 && !g_stop; ++i) {
        TryInjectTaps();
        if ((g_uwpTapReady || g_processName == L"systemsettings.exe") &&
            (g_winuiTapReady || (g_processName != L"explorer.exe" &&
                                 g_processName != L"systemsettings.exe"))) {
            break;
        }
        Sleep(250);
    }

    while (!g_stop) {
        TryInjectTaps();
        Sleep(250);
    }
}

void ApplyDarkMenus() {
    HMODULE uxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr,
                                     LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!uxtheme) {
        return;
    }
    g_setPreferredAppMode =
        reinterpret_cast<SetPreferredAppMode_t>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    g_flushMenuThemes =
        reinterpret_cast<FlushMenuThemes_t>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136)));
    if (g_flushMenuThemes) {
        g_flushMenuThemes();
    }
    if (g_setPreferredAppMode) {
        g_setPreferredAppMode(2);  // ForceDark
    }
}

void RestoreDarkMenus() {
    if (g_flushMenuThemes) {
        g_flushMenuThemes();
    }
    if (g_setPreferredAppMode) {
        g_setPreferredAppMode(0);
    }
}

bool IsShellChromeWindow(HWND hwnd) {
    return ClassIs(hwnd, L"CabinetWClass") ||
           ClassIs(hwnd, L"Shell_TrayWnd") ||
           ClassIs(hwnd, L"Shell_SecondaryTrayWnd") ||
           ClassIs(hwnd, L"ApplicationFrameWindow") ||
           ClassIs(hwnd, L"Windows.UI.Core.CoreWindow");
}

HRESULT WINAPI DwmSetWindowAttribute_Hook(HWND hwnd, DWORD attribute,
                                          LPCVOID value, DWORD size) {
    if ((attribute == DWMWA_SYSTEMBACKDROP_TYPE || attribute == 38) &&
        IsShellChromeWindow(hwnd)) {
        int none = DWMSBT_NONE;
        return DwmSetWindowAttribute_Original(hwnd, DWMWA_SYSTEMBACKDROP_TYPE,
                                              &none, sizeof(none));
    }
    return DwmSetWindowAttribute_Original(hwnd, attribute, value, size);
}

void StartShellStyling() {
    ApplyDarkMenus();
    if (!DwmSetWindowAttribute_Original) {
        WindhawkUtils::SetFunctionHook(DwmSetWindowAttribute,
                                       DwmSetWindowAttribute_Hook,
                                       &DwmSetWindowAttribute_Original);
    }
    if (IsKnownShellProcess()) {
        g_styleThread = std::thread(StyleThreadMain);
    }
}

void StopShellStyling() {
    RestoreDarkMenus();
    if (g_styleThread.joinable()) {
        g_styleThread.join();
    }
}


BOOL Wh_ModInit() {
    g_processName = CurrentProcessName();
    LoadSettings();
    StartShellStyling();
    g_thread = std::thread(ThreadMain);
    return TRUE;
}

void Wh_ModSettingsChanged() {
    LoadSettings();
}

void Wh_ModUninit() {
    g_stop = true;
    StopShellStyling();
    if (g_messageWindow) {
        PostMessageW(g_messageWindow, WM_CLOSE, 0, 0);
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

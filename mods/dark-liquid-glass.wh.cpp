// ==WindhawkMod==
// @id dark-liquid-glass
// @name Dark Liquid Glass
// @description Draws refracting dark liquid glass behind the Windows 11 shell.
// @version 1.0.0
// @author Dark Liquid Glass
// @include explorer.exe
// @include StartMenuExperienceHost.exe
// @include SearchHost.exe
// @include ShellExperienceHost.exe
// @include ShellHost.exe
// @include SystemSettings.exe
// @include notepad.exe
// @architecture x86-64
// @compilerOptions -lole32 -loleaut32 -lruntimeobject -lwindowsapp -luuid -ldxguid -luser32 -lgdi32 -ldwmapi -ld3d11 -ld2d1 -ldcomp -limm32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Dark Liquid Glass

Places a click-through glass window directly behind each supported surface.
The glass captures the pixels behind that surface, blurs them, and bends them
along the edge with a displacement map. The wallpaper and the windows behind
refract through the panel. This is a lens, not a blur brush.

The surface itself has to be transparent. Use the theme files in this pack
with the Windows 11 styler mods so the panel fills are cleared and the glass
can show through.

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

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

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

    if (g_processName == L"explorer.exe" ||
        g_processName == L"systemsettings.exe" || classic) {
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
    if (g_processName == L"explorer.exe" ||
        g_processName == L"systemsettings.exe" || IsClassicProcess()) {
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

BOOL Wh_ModInit() {
    g_processName = CurrentProcessName();
    LoadSettings();
    g_thread = std::thread(ThreadMain);
    return TRUE;
}

void Wh_ModSettingsChanged() {
    LoadSettings();
}

void Wh_ModUninit() {
    g_stop = true;
    if (g_messageWindow) {
        PostMessageW(g_messageWindow, WM_CLOSE, 0, 0);
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

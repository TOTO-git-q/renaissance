#include "dxgi_min.h"

// DPI-Aware 3-Mode Silicon Proof Probe for \\.\DISPLAY5 (RTX 5060)
// Usage: probe_singularity.exe [borderless | exclusive]
// Declares PER_MONITOR_AWARE_V2 so HWND is pixel-exact 3840x2160 (rot=1) or 2160x3840 (rot=4).

extern "C" int _fltused = 0;
extern "C" void* __cdecl memset(void* dst, int val, size_t count) {
    unsigned char* p = (unsigned char*)dst;
    while (count--) *p++ = (unsigned char)val;
    return dst;
}
extern "C" void* __cdecl memcpy(void* dst, const void* src, size_t count) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    while (count--) *d++ = *s++;
    return dst;
}

struct WNDCLASSEXW {
    UINT cbSize, style;
    intptr_t (WINAPI* lpfnWndProc)(HWND, UINT, uintptr_t, intptr_t);
    int cbClsExtra, cbWndExtra;
    HMODULE hInstance;
    HANDLE hIcon, hCursor, hbrBackground;
    LPCWSTR lpszMenuName, lpszClassName;
    HANDLE hIconSm;
};
struct MSG { HWND hwnd; UINT message; uintptr_t wParam; intptr_t lParam; DWORD time; POINT pt; DWORD lPrivate; };

extern "C" {
    WORD     WINAPI RegisterClassExW(const WNDCLASSEXW*);
    HWND     WINAPI CreateWindowExW(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HANDLE, HMODULE, void*);
    BOOL     WINAPI ShowWindow(HWND, int);
    BOOL     WINAPI UpdateWindow(HWND);
    BOOL     WINAPI PeekMessageW(MSG*, HWND, UINT, UINT, UINT);
    BOOL     WINAPI TranslateMessage(const MSG*);
    intptr_t WINAPI DispatchMessageW(const MSG*);
    intptr_t WINAPI DefWindowProcW(HWND, UINT, uintptr_t, intptr_t);
    BOOL     WINAPI DestroyWindow(HWND);
    BOOL     WINAPI SetForegroundWindow(HWND);
    void     WINAPI ExitProcess(UINT);
    HANDLE   WINAPI GetStdHandle(DWORD);
    LPWSTR   WINAPI GetCommandLineW();
}

static HANDLE g_hOut = nullptr;
static void PrintLine(const char* s) {
    if (!g_hOut) return;
    DWORD len = 0; while (s[len]) len++;
    DWORD w = 0;
    WriteFile(g_hOut, s, len, &w, nullptr);
    WriteFile(g_hOut, "\r\n", 2, &w, nullptr);
}

static intptr_t WINAPI ProbeWndProc(HWND h, UINT m, uintptr_t w, intptr_t l) {
    return DefWindowProcW(h, m, w, l);
}

typedef HRESULT (WINAPI* PFN_D3D11CreateDevice)(void*, UINT, HMODULE, UINT, const UINT*, UINT, UINT, IUnknownExact**, UINT*, IUnknownExact**);
typedef HRESULT (WINAPI* PFN_CreateDXGIFactory1)(REFIID, void**);
typedef HRESULT (WINAPI* PFN_EnumAdapters1)(void*, UINT, IUnknownExact**);
typedef HRESULT (WINAPI* PFN_EnumOutputs)(void*, UINT, IDXGIOutput**);
typedef BOOL    (WINAPI* PFN_SetProcessDpiAwarenessContext)(HANDLE);

static void PumpMessages() {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, 1)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

static bool HasArg(LPCWSTR cmd, LPCWSTR sub) {
    for (int i = 0; cmd && cmd[i]; i++) {
        int j = 0;
        while (sub[j] && cmd[i + j] && ((cmd[i + j] | 32) == (sub[j] | 32))) j++;
        if (!sub[j]) return true;
    }
    return false;
}

extern "C" void WINAPI mainCRTStartup() {
    g_hOut = GetStdHandle((DWORD)-11);

    // CRITICAL: Declare PER_MONITOR_AWARE_V2 (-4) BEFORE any DXGI/User32 geometry queries!
    HMODULE hUser = LoadLibraryW(L"user32.dll");
    if (hUser) {
        auto fnDpi = (PFN_SetProcessDpiAwarenessContext)GetProcAddress(hUser, "SetProcessDpiAwarenessContext");
        if (fnDpi) fnDpi((HANDLE)(intptr_t)-4);
    }

    bool wantExclusive = HasArg(GetCommandLineW(), L"exclusive");

    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    int64_t freq = fq.QuadPart ? fq.QuadPart : 10000000;

    HMODULE hDxgi  = LoadLibraryW(L"dxgi.dll");
    HMODULE hD3d11 = LoadLibraryW(L"d3d11.dll");
    HMODULE hGdi   = LoadLibraryW(L"gdi32.dll");
    if (!hDxgi || !hD3d11 || !hGdi) { PrintLine("DLL load failed"); ExitProcess(1); }

    auto fnFac1   = (PFN_CreateDXGIFactory1)GetProcAddress(hDxgi, "CreateDXGIFactory1");
    auto fnDev    = (PFN_D3D11CreateDevice)GetProcAddress(hD3d11, "D3D11CreateDevice");
    auto fnKmtOp  = (PFN_D3DKMTOpenAdapterFromGdiDisplayName)GetProcAddress(hGdi, "D3DKMTOpenAdapterFromGdiDisplayName");
    auto fnKmtVb  = (PFN_D3DKMTWaitForVerticalBlankEvent)GetProcAddress(hGdi, "D3DKMTWaitForVerticalBlankEvent");
    auto fnKmtCl  = (PFN_D3DKMTCloseAdapter)GetProcAddress(hGdi, "D3DKMTCloseAdapter");

    IUnknownExact* fac1 = nullptr;
    fnFac1(IID_IDXGIFactory1, (void**)&fac1);

    IUnknownExact* targetAdapter = nullptr;
    IDXGIOutput* targetOutput = nullptr;
    DXGI_OUTPUT_DESC od = {};
    auto fnEnumAd = (PFN_EnumAdapters1)GetVTable(fac1)[12];
    for (UINT i = 0; ; i++) {
        IUnknownExact* ad = nullptr;
        if (FAILED(fnEnumAd(fac1, i, &ad)) || !ad) break;
        auto fnEnumOut = (PFN_EnumOutputs)GetVTable(ad)[7];
        for (UINT j = 0; ; j++) {
            IDXGIOutput* out = nullptr;
            if (FAILED(fnEnumOut(ad, j, &out)) || !out) break;
            DXGI_OUTPUT_DESC d = {};
            out->GetDesc(&d);
            bool isD5 = false;
            for (int k = 0; d.DeviceName[k]; k++) {
                if (d.DeviceName[k] == L'5' && d.DeviceName[k+1] == 0) { isD5 = true; break; }
            }
            if (isD5) {
                targetAdapter = ad;
                targetOutput = out;
                od = d;
                break;
            }
            out->Release();
        }
        if (targetOutput) break;
        ad->Release();
    }
    if (!targetOutput || !targetAdapter) { PrintLine("DISPLAY5 not found!"); ExitProcess(2); }

    int monX = od.DesktopCoordinates.left;
    int monY = od.DesktopCoordinates.top;
    int monW = od.DesktopCoordinates.right - od.DesktopCoordinates.left;
    int monH = od.DesktopCoordinates.bottom - od.DesktopCoordinates.top;
    char msg[256];
    wsprintfA(msg, "DPI-AWARE DISPLAY5: rect=[%d,%d,%d,%d] (%dx%d) rot=%u mode=%s",
              monX, monY, od.DesktopCoordinates.right, od.DesktopCoordinates.bottom,
              monW, monH, od.Rotation, wantExclusive ? "EXCLUSIVE" : "BORDERLESS");
    PrintLine(msg);

    IUnknownExact *d3dDev = nullptr, *d3dCtx = nullptr;
    UINT fl = 0;
    HRESULT hr = fnDev(targetAdapter, 0, nullptr, 0, nullptr, 0, 7, &d3dDev, &fl, &d3dCtx);
    if (FAILED(hr) || !d3dDev) { PrintLine("D3D11CreateDevice failed"); ExitProcess(3); }

    // Set MaxFrameLatency=1 on IDXGIDevice1
    IUnknownExact* dxgiDev1 = nullptr;
    if (SUCCEEDED(d3dDev->QueryInterface(IID_IDXGIDevice1, (void**)&dxgiDev1)) && dxgiDev1) {
        typedef HRESULT (WINAPI* PFN_SetMaxLat)(void*, UINT);
        ((PFN_SetMaxLat)GetVTable(dxgiDev1)[12])(dxgiDev1, 1);
        dxgiDev1->Release();
    }

    IUnknownExact* fac2 = nullptr;
    fac1->QueryInterface(IID_IDXGIFactory2, (void**)&fac2);

    D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME oa = {};
    for (int k = 0; k < 31 && od.DeviceName[k]; k++) oa.DeviceName[k] = od.DeviceName[k];
    UINT kmtAd = 0, kmtVid = 0;
    if (fnKmtOp && fnKmtOp(&oa) == 0) { kmtAd = oa.hAdapter; kmtVid = oa.VidPnSourceId; }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ProbeWndProc;
    wc.lpszClassName = L"SingularityProbeV2";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST, L"SingularityProbeV2", L"SingularityProbeV2",
        0x90000000u /* WS_POPUP | WS_VISIBLE */,
        monX, monY, monW, monH, nullptr, nullptr, nullptr, nullptr);
    ShowWindow(hwnd, 5);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    PumpMessages();

    DXGI_SWAP_CHAIN_DESC1 d1 = {};
    d1.Width = (UINT)monW; d1.Height = (UINT)monH;
    d1.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d1.SampleDesc.Count = 1;
    d1.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d1.BufferCount = 3;
    d1.Scaling = wantExclusive ? DXGI_SCALING_STRETCH : DXGI_SCALING_NONE;
    d1.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d1.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    d1.Flags = wantExclusive ? DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH : DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

    DXGI_SWAP_CHAIN_FULLSCREEN_DESC fsd = {};
    fsd.RefreshRate.Numerator = 60; fsd.RefreshRate.Denominator = 1;
    fsd.ScanlineOrdering = 1; fsd.Scaling = 0; fsd.Windowed = TRUE;

    auto fnCreateHwnd = (PFN_CreateSwapChainForHwnd)GetVTable(fac2)[15];
    IDXGISwapChain1* sc = nullptr;
    hr = fnCreateHwnd(fac2, d3dDev, hwnd, &d1, wantExclusive ? &fsd : nullptr, nullptr, &sc);
    wsprintfA(msg, "CreateSwapChainForHwnd(%dx%d, %s) hr=0x%08x", monW, monH, wantExclusive ? "EXCL" : "TEAR", (UINT)hr);
    PrintLine(msg);

    if (SUCCEEDED(hr) && sc) {
        if (wantExclusive) {
            DXGI_MODE_DESC tm = {};
            tm.Width = (UINT)monW; tm.Height = (UINT)monH;
            tm.RefreshRate.Numerator = 60; tm.RefreshRate.Denominator = 1;
            tm.Format = DXGI_FORMAT_R8G8B8A8_UNORM; tm.ScanlineOrdering = 1;
            sc->ResizeTarget(&tm);
            PumpMessages();
            HRESULT hrFs = sc->SetFullscreenState(TRUE, targetOutput);
            PumpMessages();
            BOOL isFs = FALSE;
            sc->GetFullscreenState(&isFs, nullptr);
            wsprintfA(msg, "SetFullscreenState(TRUE, DISPLAY5) hr=0x%08x isFS=%d", (UINT)hrFs, isFs ? 1 : 0);
            PrintLine(msg);
            sc->ResizeBuffers(3, (UINT)monW, (UINT)monH, DXGI_FORMAT_R8G8B8A8_UNORM, d1.Flags);
        }

        IUnknownExact* back0 = nullptr;
        IUnknownExact* rtv = nullptr;
        if (SUCCEEDED(sc->GetBuffer(0, IID_ID3D11Texture2D, (void**)&back0)) && back0) {
            ((PFN_D3D11CreateRTV)GetVTable(d3dDev)[9])(d3dDev, back0, nullptr, &rtv);
            back0->Release();
        }
        typedef void (WINAPI* PFN_ClearRTV)(void*, IUnknownExact*, const float[4]);
        auto fnClear = (PFN_ClearRTV)GetVTable(d3dCtx)[50];
        auto fnFlush = (PFN_D3D11Flush)GetVTable(d3dCtx)[111];

        LARGE_INTEGER t0, now;
        QueryPerformanceCounter(&t0);
        UINT frames = 0;
        for (;;) {
            PumpMessages();
            if (rtv) {
                float c[4] = { wantExclusive ? 0.35f : 0.05f, 0.25f + 0.2f * (float)(frames & 1), 0.45f, 1.0f };
                fnClear(d3dCtx, rtv, c);
                fnFlush(d3dCtx);
            }
            if (wantExclusive) {
                sc->Present(1, 0);
            } else {
                if (kmtAd && fnKmtVb) {
                    D3DKMT_WAITFORVERTICALBLANKEVENT wvb = { kmtAd, 0, kmtVid };
                    fnKmtVb(&wvb);
                }
                sc->Present(0, DXGI_PRESENT_ALLOW_TEARING);
            }
            frames++;
            QueryPerformanceCounter(&now);
            if (((now.QuadPart - t0.QuadPart) * 1000LL) / freq >= 8000) break;
        }
        wsprintfA(msg, "Done: %u frames in 8s", frames);
        PrintLine(msg);
        if (rtv) rtv->Release();
        if (wantExclusive) sc->SetFullscreenState(FALSE, nullptr);
        sc->Release();
    }

    if (kmtAd && fnKmtCl) { D3DKMT_CLOSEADAPTER ca = { kmtAd }; fnKmtCl(&ca); }
    DestroyWindow(hwnd);
    fac2->Release();
    d3dCtx->Release();
    d3dDev->Release();
    targetOutput->Release();
    targetAdapter->Release();
    fac1->Release();
    ExitProcess(0);
}

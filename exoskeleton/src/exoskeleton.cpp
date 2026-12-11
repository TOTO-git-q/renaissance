#include "dxgi_min.h"
#include "audio_exo.h"

// ============================================================================
// EXOSKELETON-0 v5.3 — powered by antigravity
// Layer-1 System-Boundary Real-Time Translator (Zero CRT | Zero Layer-2/3)
// ============================================================================

#pragma pack(push, 4)
struct ExoskeletonState {
    UINT32 abi_version;         // 1
    UINT32 flags;               // bit0=ACTIVE, bit1=VIDEO_PACED, bit2=SINGULARITY_ACTIVE,
                                // bit3=AUDIO_ARMED, bit4=AUDIO_EXCL_LOCKED,
                                // bit5=RT_BOOST, bit6=TEARING_ACTIVE
    UINT32 pacer_mode;          // 0=singularity, 1=scanline, 2=waitable, 3=native
    UINT32 present_count;       // live present count
    UINT32 last_jit_us;         // last adaptive JIT wait (us)
    UINT32 audio_buffer_frames; // e.g. 192
    UINT32 audio_sample_rate;   // e.g. 48000
    UINT32 audio_bits;          // e.g. 16
    UINT32 audio_channels;      // e.g. 2
    UINT32 last_audio_us;       // last SSE2 transcode duration (us)
    UINT32 reserved[6];
};
#pragma pack(pop)

static constexpr UINT32 EXO_FLAG_ACTIVE            = 1u << 0;
static constexpr UINT32 EXO_FLAG_VIDEO_PACED       = 1u << 1;
static constexpr UINT32 EXO_FLAG_SINGULARITY       = 1u << 2;
static constexpr UINT32 EXO_FLAG_AUDIO_ARMED       = 1u << 3;
static constexpr UINT32 EXO_FLAG_AUDIO_EXCL_LOCKED = 1u << 4;
static constexpr UINT32 EXO_FLAG_RT_BOOST          = 1u << 5;
static constexpr UINT32 EXO_FLAG_TEARING_ACTIVE    = 1u << 6;

static volatile LONG   g_exoVideoActive       = 0;
static volatile LONG   g_exoSingularityActive = 0;
static volatile LONG   g_exoTearingActive     = 0;
static volatile UINT32 g_exoPresentCount      = 0;
static volatile UINT32 g_exoLastJitUs         = 0;
static volatile LONG   g_exoBootHold          = 0;
static volatile LONG   g_exoBootReleased      = 0;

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

static void* AllocMem(size_t sz) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sz); }
static void  FreeMem(void* p)    { if (p) HeapFree(GetProcessHeap(), 0, p); }

void* operator new(size_t sz) noexcept { return AllocMem(sz); }
void  operator delete(void* p) noexcept { FreeMem(p); }
void  operator delete(void* p, size_t) noexcept { FreeMem(p); }

// ----------------------------------------------------------------------------
// Globals, Dynamic OS APIs & Configuration
// ----------------------------------------------------------------------------
static HMODULE g_hSelf = nullptr;
static HMODULE g_hRealDxgi = nullptr;
static CRITICAL_SECTION g_cs;
static volatile LONG g_initialized = 0;

static HANDLE  g_hLog = (HANDLE)(intptr_t)-1;
static int64_t g_qpcFreq = 10000000;
static int64_t g_qpcStart = 0;

static PFN_D3DKMTOpenAdapterFromGdiDisplayName g_fnKmtOpen = nullptr;
static PFN_D3DKMTCloseAdapter                  g_fnKmtClose = nullptr;
static PFN_D3DKMTWaitForVerticalBlankEvent     g_fnKmtWaitVB = nullptr;
static PFN_D3DKMTGetScanLine                   g_fnKmtGetSL = nullptr;
static PFN_NtSetTimerResolution                g_fnNtSetTimerRes = nullptr;
static PFN_AvSetMmThreadCharacteristicsW       g_fnAvSetMm = nullptr;
static PFN_AvSetMmThreadPriority               g_fnAvSetPrio = nullptr;
static PFN_DwmGetWindowAttribute               g_fnDwmGetAttr = nullptr;
static bool g_rtBoostApplied = false;
static bool g_isSinmaiExe = false;

// Singularity Display Orientation Backup & Unity HWND Shield
static volatile LONG g_displayRotatedByUs = 0; // 0 = idle/restored, 1 = rotated by us, 2 = restore in progress
static volatile LONG g_shieldActive = 0;
static volatile LONG g_shieldTransitioning = 0;
static UINT          g_shieldOrigW = 0;
static UINT          g_shieldOrigH = 0;
static wchar_t       g_savedDevName[32] = {};
static DEVMODEW      g_savedDm = {};
static HWND          g_shieldedUnityHwnd = nullptr;
static PFN_WndProc   g_origUnityWndProc = nullptr;
static volatile HWND g_portalHwndLive = nullptr;
static UINT64        g_lastZHealLogMs = 0;

enum PacerMode {
    PACER_SINGULARITY = 0, // Twin-HWND Zero-Rotation Direct-Scanout Portal (rot=4 -> rot=1 -> Hardware: Independent Flip!)
    PACER_SCANLINE    = 1, // Direct D3DKMT VBlank + ALLOW_TEARING on Unity HWND
    PACER_WAITABLE    = 2, // Classic Flip-Model + WaitableObject + Present(sync_override, 0)
    PACER_NATIVE      = 3  // Flip-Model following game sync interval
};

struct FlipConfig {
    bool      enableFlip;
    bool      logOnly;
    PacerMode pacer;
    int       syncOverride;
    int       bufferCount;
    int       maxLatency;
    bool      useWaitable;
    bool      drainInitialToken;
    bool      allowTearing;
    bool      preRotate;
    bool      rotateFlip180;
    bool      scalingNone;
    bool      topmost;
    bool      rtBoost;
    bool      singularityTearing;     // 1 = D3DKMT VBlank + Present(0, ALLOW_TEARING) (~0.5ms); 0 = Present(1,0) + Waitable
    int       singularityDelayFrames; // Wait N frames after boot before switching rot=4 -> rot=1 (default 90)
    int       jitMarginMs;
    int       jitMaxDelayMs;
    int       scanlineOffsetUs;
    ExoAudioMode audioMode;           // Layer-1 COM-boundary WASAPI transcoder (auto_excl / raw_shared / off)
    int          audioBufferMs;       // Target Exclusive DMA buffer in ms (3..20, default 4)
    bool      debugStats;             // 0 = ZERO render-thread log/COM/Win32 I/O during gameplay! 1 = verbose 5s stats
    bool      anyProcess;
    wchar_t   targetDisplay[32];      // Optional GDI device name for startup self-heal (e.g. \\.\DISPLAY2)
    UINT      selfHealOrient;         // Saved portrait DMDO_* (1 or 3)
    UINT      selfHealW;              // Saved portrait width
    UINT      selfHealH;              // Saved portrait height
    UINT      selfHealHz;             // Saved portrait refresh rate
};

static FlipConfig g_cfg = {
    true,              // enableFlip
    false,             // logOnly
    PACER_SINGULARITY, // pacer
    1,                 // syncOverride
    3,                 // bufferCount
    1,                 // maxLatency
    true,              // useWaitable
    true,              // drainInitialToken
    true,              // allowTearing
    false,             // preRotate
    false,             // rotateFlip180
    true,              // scalingNone
    true,              // topmost
    true,              // rtBoost
    false,             // singularityTearing (0 = Present(1,0) + Waitable(MaxLatency=1) zero-jitter Hardware Independent Flip)
    90,                // singularityDelayFrames
    0,                 // jitMarginMs (0 = disabled: full 16.67ms headroom, zero deltaTime rubber-band jitter)
    0,                 // jitMaxDelayMs
    0,                 // scanlineOffsetUs
    EXO_AUDIO_AUTO_EXCL, // audioMode
    4,                 // audioBufferMs
    false,             // debugStats
    false,             // anyProcess
    {},                // targetDisplay
    0,                 // selfHealOrient
    0,                 // selfHealW
    0,                 // selfHealH
    60                 // selfHealHz
};

static bool g_targetProcess = false;

// Original System32\dxgi.dll exports (Ordinals 1..20)
extern "C" {
    void* g_orig_ApplyCompatResolutionQuirking = nullptr;
    void* g_orig_CompatString = nullptr;
    void* g_orig_CompatValue = nullptr;
    void* g_orig_DXGIDumpJournal = nullptr;
    void* g_orig_PIXBeginCapture = nullptr;
    void* g_orig_PIXEndCapture = nullptr;
    void* g_orig_PIXGetCaptureState = nullptr;
    void* g_orig_SetAppCompatStringPointer = nullptr;
    void* g_orig_UpdateHMDEmulationStatus = nullptr;
    void* g_orig_CreateDXGIFactory = nullptr;
    void* g_orig_CreateDXGIFactory1 = nullptr;
    void* g_orig_CreateDXGIFactory2 = nullptr;
    void* g_orig_DXGID3D10CreateDevice = nullptr;
    void* g_orig_DXGID3D10CreateLayeredDevice = nullptr;
    void* g_orig_DXGID3D10GetLayeredDeviceSize = nullptr;
    void* g_orig_DXGID3D10RegisterLayers = nullptr;
    void* g_orig_DXGIDeclareAdapterRemovalSupport = nullptr;
    void* g_orig_DXGIDisableVBlankVirtualization = nullptr;
    void* g_orig_DXGIGetDebugInterface1 = nullptr;
    void* g_orig_DXGIReportAdapterConfiguration = nullptr;
}

static PFN_CreateSwapChain        g_origCreateSwapChain = nullptr;
static PFN_CreateSwapChainForHwnd g_origCreateSwapChainForHwnd = nullptr;
static volatile DWORD             g_inOurCreateTid = 0;

// ----------------------------------------------------------------------------
// Tiny string / logging helpers (zero CRT, minimal stack)
// ----------------------------------------------------------------------------
static size_t StrLenW(const wchar_t* s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}
static bool EndsWithNoCaseW(const wchar_t* str, const wchar_t* suffix) {
    size_t ls = StrLenW(str), lf = StrLenW(suffix);
    if (ls < lf) return false;
    const wchar_t* p = str + (ls - lf);
    for (size_t i = 0; i < lf; i++) {
        wchar_t a = p[i], b = suffix[i];
        if (a >= L'A' && a <= L'Z') a += 32;
        if (b >= L'A' && b <= L'Z') b += 32;
        if (a != b) return false;
    }
    return true;
}
static bool StrEqNoCaseW(const wchar_t* a, const wchar_t* b) {
    while (*a && *b) {
        wchar_t ca = *a++, cb = *b++;
        if (ca >= L'A' && ca <= L'Z') ca += 32;
        if (cb >= L'A' && cb <= L'Z') cb += 32;
        if (ca != cb) return false;
    }
    return *a == 0 && *b == 0;
}
static void CopyStrW(wchar_t* dst, size_t cap, const wchar_t* src) {
    size_t i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}
static void WideToAscii(const wchar_t* src, char* dst, size_t maxDst) {
    size_t i = 0;
    if (!maxDst) return;
    while (src && src[i] && i + 1 < maxDst) {
        wchar_t c = src[i];
        dst[i] = (c >= 32 && c < 127) ? (char)c : '?';
        i++;
    }
    dst[i] = '\0';
}

static char g_logLineBuf[1024];

static void LogRaw(const char* line) {
    if (g_hLog == (HANDLE)(intptr_t)-1) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    int64_t us = ((now.QuadPart - g_qpcStart) * 1000000LL) / (g_qpcFreq ? g_qpcFreq : 1);
    int sec = (int)(us / 1000000LL);
    int ms  = (int)((us % 1000000LL) / 1000LL);

    EnterCriticalSection(&g_cs);
    int n = wsprintfA(g_logLineBuf, "[%04d.%03d][T:%u] %s\r\n", sec, ms, (UINT)GetCurrentThreadId(), line);
    if (n > 0) {
        DWORD written = 0;
        WriteFile(g_hLog, g_logLineBuf, (DWORD)n, &written, nullptr);
    }
    LeaveCriticalSection(&g_cs);
}

static void LogFlush(const char* line) {
    LogRaw(line);
    if (g_hLog != (HANDLE)(intptr_t)-1) {
        EnterCriticalSection(&g_cs);
        if (g_hLog != (HANDLE)(intptr_t)-1) FlushFileBuffers(g_hLog);
        LeaveCriticalSection(&g_cs);
    }
}

static const char* FormatName(DXGI_FORMAT fmt) {
    switch (fmt) {
        case DXGI_FORMAT_UNKNOWN:             return "UNKNOWN";
        case DXGI_FORMAT_R16G16B16A16_FLOAT:  return "R16G16B16A16_FLOAT";
        case DXGI_FORMAT_R10G10B10A2_UNORM:   return "R10G10B10A2_UNORM";
        case DXGI_FORMAT_R8G8B8A8_UNORM:      return "R8G8B8A8_UNORM";
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return "R8G8B8A8_UNORM_SRGB";
        case DXGI_FORMAT_B8G8R8A8_UNORM:      return "B8G8R8A8_UNORM";
        case DXGI_FORMAT_B8G8R8X8_UNORM:      return "B8G8R8X8_UNORM";
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return "B8G8R8A8_UNORM_SRGB";
        case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return "B8G8R8X8_UNORM_SRGB";
        default:                              return "OTHER";
    }
}

static const char* SwapEffectName(UINT se) {
    switch (se) {
        case DXGI_SWAP_EFFECT_DISCARD:         return "DISCARD(BitBlt)";
        case DXGI_SWAP_EFFECT_SEQUENTIAL:      return "SEQUENTIAL(BitBlt)";
        case DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL: return "FLIP_SEQUENTIAL";
        case DXGI_SWAP_EFFECT_FLIP_DISCARD:    return "FLIP_DISCARD";
        default:                               return "OTHER";
    }
}

static const char* PacerName(PacerMode p) {
    switch (p) {
        case PACER_SINGULARITY: return "singularity";
        case PACER_SCANLINE:    return "scanline";
        case PACER_WAITABLE:    return "waitable";
        default:                return "native";
    }
}

static DXGI_FORMAT ToFlipCompatibleFormat(DXGI_FORMAT fmt) {
    switch (fmt) {
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_B8G8R8X8_UNORM:      return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_UNKNOWN:             return DXGI_FORMAT_R8G8B8A8_UNORM;
        default:                              return fmt;
    }
}

static void GetDirOfModule(HMODULE hMod, wchar_t* outDir, size_t cap) {
    DWORD len = GetModuleFileNameW(hMod, outDir, (DWORD)cap);
    if (len == 0 || len >= cap) { outDir[0] = 0; return; }
    while (len > 0 && outDir[len - 1] != L'\\' && outDir[len - 1] != L'/') len--;
    outDir[len] = 0;
}

static void AppendStrW(wchar_t* dst, size_t cap, const wchar_t* src) {
    size_t d = StrLenW(dst);
    size_t i = 0;
    while (src[i] && d + 1 < cap) dst[d++] = src[i++];
    dst[d] = 0;
}

// ----------------------------------------------------------------------------
// Singularity Safe Display Orientation Restore (idempotent, retrying, multi-hooked!)
// ----------------------------------------------------------------------------
static void RestoreDisplayOrientationOnce(const char* reason) {
    // CAS 1 -> 2 (in-progress) so we only consume the flag to 0 AFTER ChangeDisplaySettingsExW succeeds!
    if (__sync_val_compare_and_swap(&g_displayRotatedByUs, 1, 2) != 1) return;
    if (g_savedDevName[0] == 0) {
        g_displayRotatedByUs = 0;
        return;
    }

    DEVMODEW dm = g_savedDm;
    dm.dmFields = 0x00000080u | 0x00080000u | 0x00100000u | 0x00400000u; // ORIENTATION | PELSWIDTH | PELSHEIGHT | FREQUENCY
    LONG rc = -1;
    for (int attempt = 0; attempt < 3; attempt++) {
        rc = ChangeDisplaySettingsExW(g_savedDevName, &dm, nullptr, 0, nullptr);
        if (rc == 0) break;
        Sleep(80);
    }
    char devA[32], msg[220];
    WideToAscii(g_savedDevName, devA, sizeof(devA));
    wsprintfA(msg, "SINGULARITY RESTORE(%s): %s -> %ux%u@%uHz orient=%u rc=%d",
              reason, devA, (UINT)dm.dmPelsWidth, (UINT)dm.dmPelsHeight,
              (UINT)dm.dmDisplayFrequency, (UINT)dm.dmDisplayOrientation, (int)rc);
    LogRaw(msg);
    g_displayRotatedByUs = (rc == 0) ? 0 : 1;
}

static intptr_t WINAPI UnityShieldWndProc(HWND hwnd, UINT msg, uintptr_t wParam, intptr_t lParam) {
    bool shouldRaisePortal = false;
    if (g_shieldActive) {
        if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) {
            return 0; // Block OS display-change cascades while running rot=1 Singularity portal
        }
        if (msg == WM_SIZE) {
            UINT newW = (UINT)(lParam & 0xFFFFu);
            UINT newH = (UINT)((lParam >> 16) & 0xFFFFu);
            bool swappedLandscape = (g_shieldOrigW > 0 && g_shieldOrigH > 0 && newW == g_shieldOrigH && newH == g_shieldOrigW);
            if (g_shieldTransitioning || swappedLandscape) return 0;
        } else if (msg == WM_WINDOWPOSCHANGING || msg == WM_WINDOWPOSCHANGED) {
            auto* wp = (const WINDOWPOS*)lParam;
            bool swappedLandscape = (wp && g_shieldOrigW > 0 && g_shieldOrigH > 0 &&
                                     wp->cx == (int)g_shieldOrigH && wp->cy == (int)g_shieldOrigW);
            if (g_shieldTransitioning || swappedLandscape) return 0;
        }
        if ((msg == WM_ACTIVATE && (wParam & 0xFFFFu) != 0) ||
            msg == WM_SETFOCUS ||
            msg == WM_WINDOWPOSCHANGED) {
            shouldRaisePortal = true;
        }
    }
    if (msg == WM_CLOSE || msg == WM_DESTROY) {
        RestoreDisplayOrientationOnce(msg == WM_CLOSE ? "WM_CLOSE" : "WM_DESTROY");
    }
    intptr_t res = g_origUnityWndProc
        ? CallWindowProcW(g_origUnityWndProc, hwnd, msg, wParam, lParam)
        : DefWindowProcW(hwnd, msg, wParam, lParam);
    if (shouldRaisePortal) {
        HWND hPortal = g_portalHwndLive;
        if (hPortal) PostMessageW(hPortal, WM_APP_PORTAL_RAISE, 0, 0);
    }
    return res;
}

static void InstallUnityShield(HWND hwnd) {
    if (!hwnd || g_shieldedUnityHwnd == hwnd) return;
    intptr_t prev = SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (intptr_t)&UnityShieldWndProc);
    if (prev) {
        g_origUnityWndProc = (PFN_WndProc)prev;
        g_shieldedUnityHwnd = hwnd;
        g_shieldActive = 1;
        char msg[160];
        wsprintfA(msg, "Singularity: Installed WM_DISPLAYCHANGE shield on Unity HWND=%p", hwnd);
        LogRaw(msg);
    }
}

static void RemoveUnityShield() {
    g_shieldActive = 0;
    if (g_shieldedUnityHwnd && g_origUnityWndProc) {
        SetWindowLongPtrW(g_shieldedUnityHwnd, GWLP_WNDPROC, (intptr_t)g_origUnityWndProc);
        g_shieldedUnityHwnd = nullptr;
        g_origUnityWndProc = nullptr;
    }
}

// ----------------------------------------------------------------------------
// Config & Dynamic OS APIs
// ----------------------------------------------------------------------------
static wchar_t g_tmpExePath[520];
static wchar_t g_tmpDir[520];
static wchar_t g_tmpIniPath[520];
static wchar_t g_tmpLogPath[520];
static wchar_t g_tmpSysDir[520];

static void LoadDynamicOsApis() {
    HMODULE hGdi = LoadLibraryW(L"gdi32.dll");
    if (hGdi) {
        g_fnKmtOpen   = (PFN_D3DKMTOpenAdapterFromGdiDisplayName)GetProcAddress(hGdi, "D3DKMTOpenAdapterFromGdiDisplayName");
        g_fnKmtClose  = (PFN_D3DKMTCloseAdapter)GetProcAddress(hGdi, "D3DKMTCloseAdapter");
        g_fnKmtWaitVB = (PFN_D3DKMTWaitForVerticalBlankEvent)GetProcAddress(hGdi, "D3DKMTWaitForVerticalBlankEvent");
        g_fnKmtGetSL  = (PFN_D3DKMTGetScanLine)GetProcAddress(hGdi, "D3DKMTGetScanLine");
    }
    HMODULE hNt = LoadLibraryW(L"ntdll.dll");
    if (hNt) g_fnNtSetTimerRes = (PFN_NtSetTimerResolution)GetProcAddress(hNt, "NtSetTimerResolution");
    HMODULE hAvrt = LoadLibraryW(L"avrt.dll");
    if (hAvrt) {
        g_fnAvSetMm   = (PFN_AvSetMmThreadCharacteristicsW)GetProcAddress(hAvrt, "AvSetMmThreadCharacteristicsW");
        g_fnAvSetPrio = (PFN_AvSetMmThreadPriority)GetProcAddress(hAvrt, "AvSetMmThreadPriority");
    }
    HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
    if (hDwm) g_fnDwmGetAttr = (PFN_DwmGetWindowAttribute)GetProcAddress(hDwm, "DwmGetWindowAttribute");
}

static void ApplyProcessRtBoost() {
    if (!g_cfg.rtBoost || g_rtBoostApplied) return;
    g_rtBoostApplied = true;
    DWORD curRes = 0;
    LONG st = -1;
    if (g_fnNtSetTimerRes) st = g_fnNtSetTimerRes(5000, 1, &curRes);
    BOOL prioOk = SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    char msg[220];
    wsprintfA(msg, "RTBoost: NtSetTimerResolution(5000) st=0x%08x cur=%u (0.1us) | HIGH_PRIORITY_CLASS=%d",
              (UINT)st, (UINT)curRes, prioOk ? 1 : 0);
    LogRaw(msg);
}

static void LoadConfigAndOpenLog() {
    g_tmpExePath[0] = 0;
    GetModuleFileNameW(nullptr, g_tmpExePath, 519);

    g_tmpDir[0] = 0;
    GetDirOfModule(g_hSelf, g_tmpDir, 519);

    g_tmpIniPath[0] = 0;
    AppendStrW(g_tmpIniPath, 519, g_tmpDir);
    AppendStrW(g_tmpIniPath, 519, L"SinmaiFlip.ini");

    wchar_t modeBuf[64] = {};
    GetPrivateProfileStringW(L"SinmaiFlip", L"mode", L"flip", modeBuf, 63, g_tmpIniPath);
    if (StrEqNoCaseW(modeBuf, L"passthrough")) {
        g_cfg.enableFlip = false; g_cfg.logOnly = false;
    } else if (StrEqNoCaseW(modeBuf, L"log")) {
        g_cfg.enableFlip = false; g_cfg.logOnly = true;
    } else {
        g_cfg.enableFlip = true; g_cfg.logOnly = false;
    }

    wchar_t pacerBuf[64] = {};
    GetPrivateProfileStringW(L"SinmaiFlip", L"pacer", L"singularity", pacerBuf, 63, g_tmpIniPath);
    if (StrEqNoCaseW(pacerBuf, L"waitable"))        g_cfg.pacer = PACER_WAITABLE;
    else if (StrEqNoCaseW(pacerBuf, L"native"))     g_cfg.pacer = PACER_NATIVE;
    else if (StrEqNoCaseW(pacerBuf, L"scanline"))   g_cfg.pacer = PACER_SCANLINE;
    else                                            g_cfg.pacer = PACER_SINGULARITY;

    g_cfg.syncOverride           = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"sync_override", 1, g_tmpIniPath);
    g_cfg.bufferCount            = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"buffer_count", 3, g_tmpIniPath);
    g_cfg.maxLatency             = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"max_latency", 1, g_tmpIniPath);
    g_cfg.useWaitable            = GetPrivateProfileIntW(L"SinmaiFlip", L"waitable", 1, g_tmpIniPath) != 0;
    g_cfg.drainInitialToken      = GetPrivateProfileIntW(L"SinmaiFlip", L"drain_initial_token", 1, g_tmpIniPath) != 0;
    g_cfg.allowTearing           = GetPrivateProfileIntW(L"SinmaiFlip", L"allow_tearing", 1, g_tmpIniPath) != 0;
    g_cfg.preRotate              = GetPrivateProfileIntW(L"SinmaiFlip", L"prerotate", 0, g_tmpIniPath) != 0;
    g_cfg.rotateFlip180          = GetPrivateProfileIntW(L"SinmaiFlip", L"rotate_flip180", 0, g_tmpIniPath) != 0;
    g_cfg.scalingNone            = GetPrivateProfileIntW(L"SinmaiFlip", L"scaling_none", 1, g_tmpIniPath) != 0;
    g_cfg.topmost                = GetPrivateProfileIntW(L"SinmaiFlip", L"topmost", 1, g_tmpIniPath) != 0;
    g_cfg.rtBoost                = GetPrivateProfileIntW(L"SinmaiFlip", L"rt_boost", 1, g_tmpIniPath) != 0;
    g_cfg.singularityTearing     = GetPrivateProfileIntW(L"SinmaiFlip", L"singularity_tearing", 0, g_tmpIniPath) != 0;
    g_cfg.singularityDelayFrames = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"singularity_delay_frames", 90, g_tmpIniPath);
    g_cfg.jitMarginMs            = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"jit_margin_ms", 0, g_tmpIniPath);
    g_cfg.jitMaxDelayMs          = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"jit_max_delay_ms", 0, g_tmpIniPath);
    g_cfg.scanlineOffsetUs       = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"scanline_offset_us", 0, g_tmpIniPath);

    wchar_t audBuf[32] = {};
    GetPrivateProfileStringW(L"SinmaiFlip", L"audio_mode", L"exclusive", audBuf, 31, g_tmpIniPath);
    if (StrEqNoCaseW(audBuf, L"off"))             g_cfg.audioMode = EXO_AUDIO_OFF;
    else if (StrEqNoCaseW(audBuf, L"raw_shared")) g_cfg.audioMode = EXO_AUDIO_RAW_SHARED;
    else                                          g_cfg.audioMode = EXO_AUDIO_AUTO_EXCL;
    g_cfg.audioBufferMs = (int)GetPrivateProfileIntW(L"SinmaiFlip", L"audio_buffer_ms", 4, g_tmpIniPath);
    if (g_cfg.audioBufferMs < 3)  g_cfg.audioBufferMs = 3;
    if (g_cfg.audioBufferMs > 20) g_cfg.audioBufferMs = 20;

    g_cfg.debugStats             = GetPrivateProfileIntW(L"SinmaiFlip", L"debug_stats", 0, g_tmpIniPath) != 0;
    g_cfg.anyProcess             = GetPrivateProfileIntW(L"SinmaiFlip", L"any_process", 0, g_tmpIniPath) != 0;
    GetPrivateProfileStringW(L"SinmaiFlip", L"target_display", L"", g_cfg.targetDisplay, 31, g_tmpIniPath);
    g_cfg.selfHealOrient         = GetPrivateProfileIntW(L"SinmaiFlip", L"self_heal_orient", 0, g_tmpIniPath);
    g_cfg.selfHealW              = GetPrivateProfileIntW(L"SinmaiFlip", L"self_heal_w", 0, g_tmpIniPath);
    g_cfg.selfHealH              = GetPrivateProfileIntW(L"SinmaiFlip", L"self_heal_h", 0, g_tmpIniPath);
    g_cfg.selfHealHz             = GetPrivateProfileIntW(L"SinmaiFlip", L"self_heal_hz", 60, g_tmpIniPath);

    if (g_cfg.bufferCount < 2) g_cfg.bufferCount = 2;
    if (g_cfg.bufferCount > 4) g_cfg.bufferCount = 4;
    if (g_cfg.maxLatency < 1) g_cfg.maxLatency = 1;
    if (g_cfg.maxLatency > 3) g_cfg.maxLatency = 3;
    if (g_cfg.singularityDelayFrames < 30) g_cfg.singularityDelayFrames = 30;
    if (g_cfg.jitMarginMs < 0) g_cfg.jitMarginMs = 0;
    if (g_cfg.jitMarginMs > 14) g_cfg.jitMarginMs = 14;
    if (g_cfg.jitMaxDelayMs < 0) g_cfg.jitMaxDelayMs = 0;
    if (g_cfg.jitMaxDelayMs > 12) g_cfg.jitMaxDelayMs = 12;

    g_isSinmaiExe   = EndsWithNoCaseW(g_tmpExePath, L"\\Sinmai.exe");
    g_targetProcess = g_cfg.anyProcess || g_isSinmaiExe || EndsWithNoCaseW(g_tmpExePath, L"\\test_harness.exe");

    if (g_targetProcess) {
        LoadDynamicOsApis();

        g_tmpLogPath[0] = 0;
        AppendStrW(g_tmpLogPath, 519, g_tmpDir);
        AppendStrW(g_tmpLogPath, 519, L"SinmaiFlip.log");
        g_hLog = CreateFileW(g_tmpLogPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        char exeA[256] = {}, modeA[32] = {}, msg[448];
        WideToAscii(g_tmpExePath, exeA, sizeof(exeA));
        WideToAscii(modeBuf, modeA, sizeof(modeA));
        wsprintfA(msg, "EXOSKELETON-0 v5.3 (powered by antigravity) loaded in PID=%u exe=%s", (UINT)GetCurrentProcessId(), exeA);
        LogRaw(msg);
        wsprintfA(msg, "Config: mode=%s pacer=%s sgTear=%d sgDelay=%df jitM=%dms flip180=%d rt=%d audioMode=%d audioBuf=%dms",
                  modeA, PacerName(g_cfg.pacer), g_cfg.singularityTearing ? 1 : 0, g_cfg.singularityDelayFrames,
                  g_cfg.jitMarginMs, g_cfg.rotateFlip180 ? 1 : 0, g_cfg.rtBoost ? 1 : 0,
                  (int)g_cfg.audioMode, g_cfg.audioBufferMs);
        LogRaw(msg);
        ApplyProcessRtBoost();

        // Arm Layer-1 Pure COM-Boundary WASAPI Audio Exoskeleton (zero C# / zero MelonLoader!)
        if (g_isSinmaiExe && g_cfg.audioMode != EXO_AUDIO_OFF) {
            ExoAudioConfig acfg = { g_cfg.audioMode, g_cfg.audioBufferMs, g_cfg.rtBoost };
            ExoAudioInstallAsync(acfg, LogRaw, g_fnAvSetMm, g_fnAvSetPrio);
        }

        // Generic startup self-heal: if target_display was left unrotated after a hard kill, snap back BEFORE Unity queries geometry!
        if (g_isSinmaiExe && g_cfg.pacer == PACER_SINGULARITY && g_cfg.targetDisplay[0] != 0 &&
            (g_cfg.selfHealOrient == 1 || g_cfg.selfHealOrient == 3) && g_cfg.selfHealW > 0 && g_cfg.selfHealH > 0) {
            DEVMODEW cur = {};
            cur.dmSize = sizeof(cur);
            if (EnumDisplaySettingsW(g_cfg.targetDisplay, (DWORD)-1, &cur) &&
                cur.dmDisplayOrientation == 0 && cur.dmPelsWidth == g_cfg.selfHealH && cur.dmPelsHeight == g_cfg.selfHealW) {
                cur.dmDisplayOrientation = g_cfg.selfHealOrient;
                cur.dmPelsWidth          = g_cfg.selfHealW;
                cur.dmPelsHeight         = g_cfg.selfHealH;
                cur.dmDisplayFrequency   = g_cfg.selfHealHz ? g_cfg.selfHealHz : 60;
                cur.dmFields = 0x00000080u | 0x00080000u | 0x00100000u | 0x00400000u;
                LONG rc = ChangeDisplaySettingsExW(g_cfg.targetDisplay, &cur, nullptr, 0, nullptr);
                char devA[32];
                WideToAscii(g_cfg.targetDisplay, devA, sizeof(devA));
                wsprintfA(msg, "Singularity Self-Heal: restored leftover rot=1 %s -> %ux%u(o=%u) rc=%d",
                          devA, g_cfg.selfHealW, g_cfg.selfHealH, g_cfg.selfHealOrient, (int)rc);
                LogRaw(msg);
                if (rc == 0) Sleep(350);
            }
        }
    }
}

extern "C" void EnsureRealDxgiLoaded() {
    if (g_initialized == 2) return;
    EnterCriticalSection(&g_cs);
    if (g_initialized != 2) {
        LARGE_INTEGER f, s;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&s);
        g_qpcFreq = f.QuadPart ? f.QuadPart : 10000000;
        g_qpcStart = s.QuadPart;

        g_tmpSysDir[0] = 0;
        UINT n = GetSystemDirectoryW(g_tmpSysDir, 500);
        if (n > 0 && g_tmpSysDir[n - 1] != L'\\') { g_tmpSysDir[n++] = L'\\'; g_tmpSysDir[n] = 0; }
        AppendStrW(g_tmpSysDir, 519, L"dxgi.dll");
        g_hRealDxgi = LoadLibraryW(g_tmpSysDir);

        if (g_hRealDxgi) {
            g_orig_ApplyCompatResolutionQuirking = GetProcAddress(g_hRealDxgi, "ApplyCompatResolutionQuirking");
            g_orig_CompatString                  = GetProcAddress(g_hRealDxgi, "CompatString");
            g_orig_CompatValue                   = GetProcAddress(g_hRealDxgi, "CompatValue");
            g_orig_DXGIDumpJournal               = GetProcAddress(g_hRealDxgi, "DXGIDumpJournal");
            g_orig_PIXBeginCapture               = GetProcAddress(g_hRealDxgi, "PIXBeginCapture");
            g_orig_PIXEndCapture                 = GetProcAddress(g_hRealDxgi, "PIXEndCapture");
            g_orig_PIXGetCaptureState            = GetProcAddress(g_hRealDxgi, "PIXGetCaptureState");
            g_orig_SetAppCompatStringPointer     = GetProcAddress(g_hRealDxgi, "SetAppCompatStringPointer");
            g_orig_UpdateHMDEmulationStatus      = GetProcAddress(g_hRealDxgi, "UpdateHMDEmulationStatus");
            g_orig_CreateDXGIFactory             = GetProcAddress(g_hRealDxgi, "CreateDXGIFactory");
            g_orig_CreateDXGIFactory1            = GetProcAddress(g_hRealDxgi, "CreateDXGIFactory1");
            g_orig_CreateDXGIFactory2            = GetProcAddress(g_hRealDxgi, "CreateDXGIFactory2");
            g_orig_DXGID3D10CreateDevice         = GetProcAddress(g_hRealDxgi, "DXGID3D10CreateDevice");
            g_orig_DXGID3D10CreateLayeredDevice  = GetProcAddress(g_hRealDxgi, "DXGID3D10CreateLayeredDevice");
            g_orig_DXGID3D10GetLayeredDeviceSize = GetProcAddress(g_hRealDxgi, "DXGID3D10GetLayeredDeviceSize");
            g_orig_DXGID3D10RegisterLayers       = GetProcAddress(g_hRealDxgi, "DXGID3D10RegisterLayers");
            g_orig_DXGIDeclareAdapterRemovalSupport = GetProcAddress(g_hRealDxgi, "DXGIDeclareAdapterRemovalSupport");
            g_orig_DXGIDisableVBlankVirtualization  = GetProcAddress(g_hRealDxgi, "DXGIDisableVBlankVirtualization");
            g_orig_DXGIGetDebugInterface1        = GetProcAddress(g_hRealDxgi, "DXGIGetDebugInterface1");
            g_orig_DXGIReportAdapterConfiguration = GetProcAddress(g_hRealDxgi, "DXGIReportAdapterConfiguration");
        }

        LoadConfigAndOpenLog();
        g_initialized = 2;
    }
    LeaveCriticalSection(&g_cs);
}

// ----------------------------------------------------------------------------
// Z-Order Auditor & Monitor Helpers
// ----------------------------------------------------------------------------
struct OverlapAuditCtx {
    HWND targetHwnd;
    RECT monRect;
    bool seenTarget;
    int  zOrder;
    int  aboveCount;
};
static wchar_t g_auditClsW[128];
static wchar_t g_auditExeW[260];

static BOOL WINAPI EnumOverlapsCb(HWND hwnd, intptr_t lParam) {
    auto* ctx = (OverlapAuditCtx*)lParam;
    ctx->zOrder++;
    if (hwnd == ctx->targetHwnd) { ctx->seenTarget = true; return TRUE; }
    if (ctx->seenTarget) return FALSE;
    if (!IsWindowVisible(hwnd)) return TRUE;

    RECT r = {};
    if (!GetWindowRect(hwnd, &r) || r.right <= r.left || r.bottom <= r.top) return TRUE;
    if (r.right <= ctx->monRect.left || r.left >= ctx->monRect.right ||
        r.bottom <= ctx->monRect.top || r.top >= ctx->monRect.bottom) return TRUE;

    if (g_fnDwmGetAttr) {
        DWORD cloaked = 0;
        if (SUCCEEDED(g_fnDwmGetAttr(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return TRUE;
    }

    ctx->aboveCount++;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    LONG ex = GetWindowLongW(hwnd, GWL_EXSTYLE);
    g_auditClsW[0] = 0;
    GetClassNameW(hwnd, g_auditClsW, 127);

    const wchar_t* exeBase = L"?";
    g_auditExeW[0] = 0;
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (hp) {
        DWORD sz = 259;
        if (QueryFullProcessImageNameW(hp, 0, g_auditExeW, &sz)) {
            exeBase = g_auditExeW;
            for (const wchar_t* p = g_auditExeW; *p; p++) if (*p == L'\\' || *p == L'/') exeBase = p + 1;
        }
        CloseHandle(hp);
    }
    char clsA[80], exeA[80], msg[320];
    WideToAscii(g_auditClsW, clsA, sizeof(clsA));
    WideToAscii(exeBase, exeA, sizeof(exeA));
    wsprintfA(msg, "Z-ABOVE[%d] hwnd=%p pid=%u exe=%s cls=%s rect=[%d,%d,%d,%d] ex=0x%08x%s",
              ctx->zOrder, hwnd, (UINT)pid, exeA, clsA,
              r.left, r.top, r.right, r.bottom, (UINT)ex,
              (ex & WS_EX_TOPMOST) ? " [TOPMOST]" : "");
    LogRaw(msg);
    return TRUE;
}

static int AuditDesktopOverlaps(HWND hwnd, const char* tag) {
    if (!hwnd) return 0;
    HMONITOR hm = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    if (!hm || !GetMonitorInfoW(hm, &mi)) return 0;

    OverlapAuditCtx ctx = {};
    ctx.targetHwnd = hwnd;
    ctx.monRect = mi.rcMonitor;
    EnumWindows(EnumOverlapsCb, (intptr_t)&ctx);

    char msg[160];
    wsprintfA(msg, "Z-Audit(%s): %d visible window(s) above HWND=%p", tag, ctx.aboveCount, hwnd);
    LogRaw(msg);
    return ctx.aboveCount;
}

static int64_t DetectMonitorRefreshPeriodUs(HWND hwnd) {
    if (!hwnd) return 16683;
    HMONITOR hm = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (!hm) return 16683;
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, &mi)) return 16683;
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(mi.szDevice, (DWORD)-1, &dm)) return 16683;
    if (dm.dmDisplayFrequency >= 24 && dm.dmDisplayFrequency <= 600) {
        if (dm.dmDisplayFrequency == 59) return 16683;
        return 1000000LL / (int64_t)dm.dmDisplayFrequency;
    }
    return 16683;
}

static UINT DetectMonitorDxgiRotation(HWND hwnd, wchar_t* outDevName, size_t devCap) {
    if (outDevName && devCap) outDevName[0] = 0;
    if (!hwnd) return DXGI_MODE_ROTATION_IDENTITY;
    HMONITOR hm = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (!hm) return DXGI_MODE_ROTATION_IDENTITY;
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, &mi)) return DXGI_MODE_ROTATION_IDENTITY;
    if (outDevName && devCap) CopyStrW(outDevName, devCap, mi.szDevice);
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(mi.szDevice, (DWORD)-1, &dm)) return DXGI_MODE_ROTATION_IDENTITY;
    switch (dm.dmDisplayOrientation) {
        case 1:  return DXGI_MODE_ROTATION_ROTATE90;
        case 2:  return DXGI_MODE_ROTATION_ROTATE180;
        case 3:  return DXGI_MODE_ROTATION_ROTATE270;
        default: return DXGI_MODE_ROTATION_IDENTITY;
    }
}

// ----------------------------------------------------------------------------
// Lossless Integer-Texel Rotation Shaders (0.08ms on RTX 5060)
// ----------------------------------------------------------------------------
static const char kRotateHlsl[] =
    "Texture2D<float4> gSrc : register(t0);\n"
    "float4 VSMain(uint id : SV_VertexID) : SV_Position {\n"
    "    float2 p = float2((id == 1) ? 3.0 : -1.0, (id == 0) ? 3.0 : -1.0);\n"
    "    return float4(p, 0.0, 1.0);\n"
    "}\n"
    "float4 PSMain270(float4 pos : SV_Position) : SV_Target {\n"
    "    uint w, h;\n"
    "    gSrc.GetDimensions(w, h);\n"
    "    int2 dst = int2(pos.xy);\n"
    "    int srcX = dst.y;\n"
    "    int srcY = int(h) - 1 - dst.x;\n"
    "    return gSrc.Load(int3(srcX, srcY, 0));\n"
    "}\n"
    "float4 PSMain90(float4 pos : SV_Position) : SV_Target {\n"
    "    uint w, h;\n"
    "    gSrc.GetDimensions(w, h);\n"
    "    int2 dst = int2(pos.xy);\n"
    "    int srcX = int(w) - 1 - dst.y;\n"
    "    int srcY = dst.x;\n"
    "    return gSrc.Load(int3(srcX, srcY, 0));\n"
    "}\n";

static bool CompileRotateShaders(
    IUnknownExact* d3dDev,
    IUnknownExact** outVS,
    IUnknownExact** outPS90,
    IUnknownExact** outPS270)
{
    *outVS = *outPS90 = *outPS270 = nullptr;
    static PFN_D3DCompile fnCompile = nullptr;
    if (!fnCompile) {
        HMODULE hComp = LoadLibraryW(L"d3dcompiler_47.dll");
        if (hComp) fnCompile = (PFN_D3DCompile)GetProcAddress(hComp, "D3DCompile");
    }
    if (!fnCompile) { LogRaw("RotateShaders: d3dcompiler_47.dll unavailable."); return false; }

    SIZE_T srcLen = sizeof(kRotateHlsl) - 1;
    ID3DBlob *vsBlob = nullptr, *ps90Blob = nullptr, *ps270Blob = nullptr, *errBlob = nullptr;
    HRESULT hr1 = fnCompile(kRotateHlsl, srcLen, "SinmaiRot.hlsl", nullptr, nullptr, "VSMain",    "vs_4_0", 0, 0, &vsBlob,    &errBlob);
    if (errBlob) { errBlob->Release(); errBlob = nullptr; }
    HRESULT hr2 = fnCompile(kRotateHlsl, srcLen, "SinmaiRot.hlsl", nullptr, nullptr, "PSMain90",  "ps_4_0", 0, 0, &ps90Blob,  &errBlob);
    if (errBlob) { errBlob->Release(); errBlob = nullptr; }
    HRESULT hr3 = fnCompile(kRotateHlsl, srcLen, "SinmaiRot.hlsl", nullptr, nullptr, "PSMain270", "ps_4_0", 0, 0, &ps270Blob, &errBlob);
    if (errBlob) { errBlob->Release(); errBlob = nullptr; }

    bool ok = false;
    if (SUCCEEDED(hr1) && SUCCEEDED(hr2) && SUCCEEDED(hr3) && vsBlob && ps90Blob && ps270Blob) {
        auto fnCreateVS = (PFN_D3D11CreateVS)GetVTable(d3dDev)[12];
        auto fnCreatePS = (PFN_D3D11CreatePS)GetVTable(d3dDev)[15];
        if (SUCCEEDED(fnCreateVS(d3dDev, vsBlob->GetBufferPointer(),    vsBlob->GetBufferSize(),    nullptr, outVS)) &&
            SUCCEEDED(fnCreatePS(d3dDev, ps90Blob->GetBufferPointer(),  ps90Blob->GetBufferSize(),  nullptr, outPS90)) &&
            SUCCEEDED(fnCreatePS(d3dDev, ps270Blob->GetBufferPointer(), ps270Blob->GetBufferSize(), nullptr, outPS270))) {
            ok = true;
        }
    }
    if (vsBlob)    vsBlob->Release();
    if (ps90Blob)  ps90Blob->Release();
    if (ps270Blob) ps270Blob->Release();

    if (!ok) {
        if (*outVS)    { (*outVS)->Release();    *outVS = nullptr; }
        if (*outPS90)  { (*outPS90)->Release();  *outPS90 = nullptr; }
        if (*outPS270) { (*outPS270)->Release(); *outPS270 = nullptr; }
        LogRaw("RotateShaders: compile or CreateShader failed.");
    }
    return ok;
}

// ----------------------------------------------------------------------------
// Dedicated Singularity Portal Thread (pure Win32 UI + Display Mode owner!)
// Touches ZERO D3D11/DXGI COM interfaces -> 100% zero deadlock!
// ----------------------------------------------------------------------------
struct PortalThreadParams {
    HWND          unityHwnd;
    wchar_t       devName[32];
    UINT          origRot;      // DXGI_MODE_ROTATION_ROTATE90 (2) or ROTATE270 (4)
    volatile LONG wndReady;     // 0=init, 1=ready, -1=failed
    HWND          portalHwnd;
    UINT          portalW;
    UINT          portalH;
};

static HWND g_portalForwardUnity = nullptr;

static void EnsurePortalAboveUnity(HWND hwnd, bool forceRaise) {
    if (!hwnd) return;
    if (g_portalForwardUnity && IsIconic(g_portalForwardUnity) != FALSE) return;

    bool visible = (IsWindowVisible(hwnd) != FALSE);
    bool unityAbove = false;
    if (g_portalForwardUnity) {
        HWND prev = GetWindow(hwnd, GW_HWNDPREV);
        for (int steps = 0; prev && steps < 64; steps++) {
            if (prev == g_portalForwardUnity) {
                unityAbove = true;
                break;
            }
            prev = GetWindow(prev, GW_HWNDPREV);
        }
    }

    if (!visible) {
        ShowWindow(hwnd, 8 /* SW_SHOWNA */);
    }
    if (!visible || unityAbove || forceRaise) {
        SetWindowPos(hwnd, (HWND)(intptr_t)-1 /* HWND_TOPMOST */, 0, 0, 0, 0,
                     SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
        if (!visible || unityAbove) {
            UINT64 nowMs = GetTickCount64();
            if (nowMs - g_lastZHealLogMs >= 5000) {
                g_lastZHealLogMs = nowMs;
                LogFlush(!visible
                    ? "Singularity Z-HEAL: Portal became hidden -> restored SW_SHOWNA + TOPMOST"
                    : "Singularity Z-HEAL: Unity HWND jumped above Portal -> restored Portal TOPMOST");
            }
        }
    }
}

static intptr_t WINAPI PortalWndProc(HWND hwnd, UINT msg, uintptr_t wParam, intptr_t lParam) {
    if (msg == WM_APP_PORTAL_QUIT) {
        DestroyWindow(hwnd);
        return 0;
    }
    if (msg == WM_APP_PORTAL_RAISE) {
        EnsurePortalAboveUnity(hwnd, false);
        return 0;
    }
    if (msg == WM_TIMER) {
        EnsurePortalAboveUnity(hwnd, false);
        return 0;
    }
    if (msg == WM_DESTROY) {
        KillTimer(hwnd, 1);
        g_portalHwndLive = nullptr;
        PostQuitMessage(0);
        return 0;
    }
    if ((msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR) && g_portalForwardUnity) {
        PostMessageW(g_portalForwardUnity, msg, wParam, lParam);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static wchar_t g_wdCmd[640];

static void AppendU64DecW(wchar_t* dst, size_t cap, UINT64 v) {
    wchar_t tmp[24];
    int n = 0;
    if (v == 0) { tmp[n++] = L'0'; }
    else { while (v > 0 && n < 23) { tmp[n++] = (wchar_t)(L'0' + (v % 10)); v /= 10; } }
    size_t d = StrLenW(dst);
    while (n > 0 && d + 1 < cap) dst[d++] = tmp[--n];
    dst[d] = 0;
}

static bool SpawnRestoreWatchdog(const wchar_t* devName, UINT origOrient, UINT origW, UINT origH, UINT origHz) {
    EnterCriticalSection(&g_cs);
    HANDLE hInheritable = nullptr;
    BOOL dupOk = DuplicateHandle(
        GetCurrentProcess(), GetCurrentProcess(),
        GetCurrentProcess(), &hInheritable,
        0x00100000u /* SYNCHRONIZE */, TRUE /* bInheritHandle */, 0);

    g_wdCmd[0] = 0;
    AppendStrW(g_wdCmd, 639, L"\"");
    AppendStrW(g_wdCmd, 639, g_tmpDir);
    AppendStrW(g_wdCmd, 639, L"singularity_watchdog.exe\" ");
    if (dupOk && hInheritable) {
        AppendStrW(g_wdCmd, 639, L"H:");
        AppendU64DecW(g_wdCmd, 639, (UINT64)(uintptr_t)hInheritable);
        AppendStrW(g_wdCmd, 639, L" ");
    } else {
        AppendU64DecW(g_wdCmd, 639, (UINT64)GetCurrentProcessId());
        AppendStrW(g_wdCmd, 639, L" ");
    }
    char argsA[128];
    wsprintfA(argsA, "%u %u %u %u ", origOrient, origW, origH, origHz);
    wchar_t argsW[128];
    int k = 0; while (argsA[k] && k < 127) { argsW[k] = (wchar_t)argsA[k]; k++; } argsW[k] = 0;
    AppendStrW(g_wdCmd, 639, argsW);
    AppendStrW(g_wdCmd, 639, devName);

    STARTUPINFOW si = {}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(
        nullptr, g_wdCmd, nullptr, nullptr,
        (dupOk && hInheritable) ? TRUE : FALSE,
        0x08000000u /* CREATE_NO_WINDOW */,
        nullptr, g_tmpDir, &si, &pi);
    if (hInheritable) CloseHandle(hInheritable);
    if (ok) {
        if (pi.hThread) CloseHandle(pi.hThread);
        if (pi.hProcess) CloseHandle(pi.hProcess);
    }
    LeaveCriticalSection(&g_cs);

    char msg[200];
    wsprintfA(msg, "Singularity Watchdog spawned ok=%d pid=%u mode=%s (armed BEFORE unrotate)",
              ok ? 1 : 0, (UINT)pi.dwProcessId, (dupOk && hInheritable) ? "INHERIT_HANDLE" : "PID");
    LogRaw(msg);
    return ok != FALSE;
}

static DWORD WINAPI SingularityPortalThreadProc(void* lpParam) {
    auto* p = (PortalThreadParams*)lpParam;
    g_portalForwardUnity = p->unityHwnd;

    // 1. Snapshot original portrait DEVMODEW
    DEVMODEW dmOrig = {};
    dmOrig.dmSize = sizeof(dmOrig);
    if (!EnumDisplaySettingsW(p->devName, (DWORD)-1, &dmOrig)) {
        LogRaw("Singularity: EnumDisplaySettingsW failed -> abort portal");
        p->wndReady = -1;
        return 1;
    }

    if (dmOrig.dmDisplayOrientation == 0) {
        LogRaw("Singularity: display already rot=1 landscape -> spawning portal directly");
    } else {
        // Save exact original portrait DEVMODEW for guaranteed restore on exit!
        CopyStrW(g_savedDevName, 32, p->devName);
        g_savedDm = dmOrig;
        g_shieldOrigW = dmOrig.dmPelsWidth;
        g_shieldOrigH = dmOrig.dmPelsHeight;

        // SAFETY INVARIANT (P0-2): Arm and verify external watchdog BEFORE rotating the display!
        // If watchdog fails to spawn, abort cleanly so a hard crash can NEVER strand the monitor!
        if (!SpawnRestoreWatchdog(p->devName, (UINT)dmOrig.dmDisplayOrientation,
                                  (UINT)dmOrig.dmPelsWidth, (UINT)dmOrig.dmPelsHeight,
                                  (UINT)dmOrig.dmDisplayFrequency)) {
            LogRaw("Singularity: Watchdog failed to spawn -> aborting unrotate to guarantee display safety!");
            p->wndReady = -1;
            return 2;
        }

        // Install WM_DISPLAYCHANGE shield on Unity HWND BEFORE switching display orientation!
        g_shieldTransitioning = 1;
        InstallUnityShield(p->unityHwnd);

        // Switch target display from Portrait (e.g. 2160x3840 orient=3) -> Native Landscape (3840x2160 orient=0)!
        DEVMODEW dmLand = dmOrig;
        dmLand.dmDisplayOrientation = 0; // DMDO_DEFAULT (rot=1!)
        dmLand.dmPelsWidth  = dmOrig.dmPelsHeight;
        dmLand.dmPelsHeight = dmOrig.dmPelsWidth;
        dmLand.dmFields = 0x00000080u | 0x00080000u | 0x00100000u | 0x00400000u;

        LONG rc = ChangeDisplaySettingsExW(p->devName, &dmLand, nullptr, 0, nullptr);
        char devA[32], msg[240];
        WideToAscii(p->devName, devA, sizeof(devA));
        wsprintfA(msg, "SINGULARITY UNROTATE: %s %ux%u(o=%u) -> %ux%u(o=0)@%uHz rc=%d",
                  devA, (UINT)dmOrig.dmPelsWidth, (UINT)dmOrig.dmPelsHeight, (UINT)dmOrig.dmDisplayOrientation,
                  (UINT)dmLand.dmPelsWidth, (UINT)dmLand.dmPelsHeight, (UINT)dmLand.dmDisplayFrequency, (int)rc);
        LogRaw(msg);

        if (rc != 0) {
            g_shieldTransitioning = 0;
            RemoveUnityShield();
            p->wndReady = -1;
            return 2;
        }
        g_displayRotatedByUs = 1;
        Sleep(450); // Let WDDM settle fresh rot=1 desktop coordinates
        g_shieldTransitioning = 0;
    }

    // Read fresh rot=1 physical desktop coordinates of target display
    DEVMODEW dmNow = {};
    dmNow.dmSize = sizeof(dmNow);
    if (!EnumDisplaySettingsW(p->devName, (DWORD)-1, &dmNow)) {
        RestoreDisplayOrientationOnce("EnumAfterUnrotateFail");
        p->wndReady = -1;
        return 3;
    }

    int px = dmNow.dmPositionX;
    int py = dmNow.dmPositionY;
    int pw = (int)dmNow.dmPelsWidth;
    int ph = (int)dmNow.dmPelsHeight;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = PortalWndProc;
    wc.lpszClassName = L"SinmaiSingularityPortalClass";
    RegisterClassExW(&wc);

    // Exact WS_EX_TOPMOST + WS_POPUP | WS_VISIBLE borderless fullscreen window on rot=1 display!
    // WS_EX_NOACTIVATE keeps keyboard focus on Unity HWND underneath while portal stays topmost above RetroBar/jine!
    HWND hPortal = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        L"SinmaiSingularityPortalClass",
        L"Sinmai Singularity Portal",
        0x90000000u /* WS_POPUP | WS_VISIBLE */,
        px, py, pw, ph,
        nullptr, nullptr, nullptr, nullptr);

    if (!hPortal) {
        LogRaw("Singularity: CreateWindowExW(Portal) failed!");
        RestoreDisplayOrientationOnce("CreatePortalFail");
        p->wndReady = -1;
        return 4;
    }

    ShowWindow(hPortal, 8 /* SW_SHOWNA */);
    SetWindowPos(hPortal, (HWND)(intptr_t)-1 /* HWND_TOPMOST */, px, py, pw, ph, SWP_NOACTIVATE);
    UpdateWindow(hPortal);
    g_portalHwndLive = hPortal;
    SetTimer(hPortal, 1, 1000, nullptr);

    char msg[240];
    wsprintfA(msg, "SINGULARITY PORTAL LIVE: hPortal=%p rect=[%d,%d,%d,%d] (%dx%d, rot=1)",
              hPortal, px, py, px + pw, py + ph, pw, ph);
    LogRaw(msg);
    AuditDesktopOverlaps(hPortal, "SingularityPortal");

    p->portalHwnd = hPortal;
    p->portalW    = (UINT)pw;
    p->portalH    = (UINT)ph;
    __sync_synchronize();
    p->wndReady   = 1;

    // Pure Win32 message pump until WM_APP_PORTAL_QUIT
    WIN32_MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}

// ----------------------------------------------------------------------------
// ShadowFlipSwapChain: Project Singularity v4.0
// ----------------------------------------------------------------------------
class ShadowFlipSwapChain final : public IDXGISwapChain3 {
public:
    ShadowFlipSwapChain(
        IDXGISwapChain1* realSc,
        IUnknownExact*   d3dDevice,
        IUnknownExact*   d3dCtx,
        IUnknownExact*   shadowTex,
        IUnknownExact*   resolveTex,
        IUnknownExact*   shadowSrv,
        IUnknownExact*   rotVS,
        IUnknownExact*   rotPS90,
        IUnknownExact*   rotPS270,
        UINT             /*preRot*/,
        UINT             swapW,
        UINT             swapH,
        const DXGI_SWAP_CHAIN_DESC& origDesc,
        DXGI_FORMAT      realFormat,
        bool             tearingSupported,
        bool             useWaitable,
        HANDLE           waitableHandle)
        : m_refCount(1)
        , m_real(realSc)
        , m_real2(nullptr)
        , m_real3(nullptr)
        , m_device(d3dDevice)
        , m_ctx(d3dCtx)
        , m_shadowTex(shadowTex)
        , m_resolveTex(resolveTex)
        , m_shadowSrv(shadowSrv)
        , m_cachedBackRtv(nullptr)
        , m_rotVS(rotVS)
        , m_rotPS90(rotPS90)
        , m_rotPS270(rotPS270)
        , m_swapW(swapW)
        , m_swapH(swapH)
        , m_origDesc(origDesc)
        , m_realFormat(realFormat)
        , m_tearingSupported(tearingSupported)
        , m_useWaitable(useWaitable)
        , m_waitable(waitableHandle)
        , m_hiResTimer(nullptr)
        , m_isFullscreen(FALSE)
        , m_portalParams(nullptr)
        , m_portalThread(nullptr)
        , m_portalSc(nullptr)
        , m_portalRtv(nullptr)
        , m_portalWaitable(nullptr)
        , m_portalActive(false)
        , m_portalLaunched(false)
        , m_portalOrigRot(DXGI_MODE_ROTATION_ROTATE270)
        , m_portalBadStreak(0)
        , m_lastPortalErrLogMs(0)
        , m_kmtAdapter(0)
        , m_kmtVidPn(0)
        , m_lastKmtRefreshMs(0)
        , m_renderThreadBoostedTid(0)
        , m_frameCount(0)
        , m_lastFlipQpc(0)
        , m_lastReturnQpc(0)
        , m_estPeriodUs(DetectMonitorRefreshPeriodUs(origDesc.OutputWindow))
        , m_peakWorkUs(4500)
        , m_jitCooldown(0)
        , m_winFrames(0)
        , m_sumPresentUs(0)
        , m_sumWorkUs(0)
        , m_sumJitUs(0)
        , m_sumIntervalUs(0)
        , m_maxIntervalUs(0)
        , m_gt20(0), m_gt25(0), m_gt30(0)
        , m_lastFlipSL(0), m_lastFlipInVB(0)
        , m_hasPrevStat(false)
        , m_prevSyncRefresh(0), m_prevPresentCount(0), m_prevSyncQpc(0)
        , m_statSamples(0), m_statSumQpcUs(0), m_statMaxQpcUs(0)
        , m_statGt25(0), m_statRefreshSkips(0)
    {
        m_kmtDevName[0] = 0;
        InitializeCriticalSection(&m_lock);
        if (m_real) {
            m_real->QueryInterface(IID_IDXGISwapChain2, (void**)&m_real2);
            m_real->QueryInterface(IID_IDXGISwapChain3, (void**)&m_real3);
        }
        if (m_device) m_device->AddRef();
        if (m_ctx) m_ctx->AddRef();

        m_hiResTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        RebuildCachedBackRtv();
        RefreshKmtMonitorBinding(m_origDesc.OutputWindow, true);

        if (m_useWaitable && m_waitable && (g_cfg.pacer == PACER_WAITABLE || g_cfg.pacer == PACER_SINGULARITY) && g_cfg.drainInitialToken) {
            for (int i = 0; i < 4; i++) {
                if (WaitForSingleObjectEx(m_waitable, 0, FALSE) != 0) break;
            }
        }
    }

    ~ShadowFlipSwapChain() {
        EnterCriticalSection(&m_lock);
        TeardownSingularityPortal();
        CloseKmtAdapter();
        if (m_cachedBackRtv) { m_cachedBackRtv->Release(); m_cachedBackRtv = nullptr; }
        if (m_shadowSrv)     { m_shadowSrv->Release();     m_shadowSrv = nullptr; }
        if (m_resolveTex)    { m_resolveTex->Release();    m_resolveTex = nullptr; }
        if (m_shadowTex)     { m_shadowTex->Release();     m_shadowTex = nullptr; }
        if (m_rotPS270)      { m_rotPS270->Release();      m_rotPS270 = nullptr; }
        if (m_rotPS90)       { m_rotPS90->Release();       m_rotPS90 = nullptr; }
        if (m_rotVS)         { m_rotVS->Release();         m_rotVS = nullptr; }
        if (m_hiResTimer)    { CloseHandle(m_hiResTimer);  m_hiResTimer = nullptr; }
        if (m_waitable)      { CloseHandle(m_waitable);    m_waitable = nullptr; }
        if (m_real3)         { m_real3->Release();         m_real3 = nullptr; }
        if (m_real2)         { m_real2->Release();         m_real2 = nullptr; }
        if (m_real)          { m_real->Release();          m_real = nullptr; }
        if (m_ctx)           { m_ctx->Release();           m_ctx = nullptr; }
        if (m_device)        { m_device->Release();        m_device = nullptr; }
        LeaveCriticalSection(&m_lock);
        DeleteCriticalSection(&m_lock);
    }

    // ---- IUnknown ----
    HRESULT WINAPI QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (GuidEq(riid, IID_IUnknown) ||
            GuidEq(riid, IID_IDXGIObject) ||
            GuidEq(riid, IID_IDXGIDeviceSubObject) ||
            GuidEq(riid, IID_IDXGISwapChain) ||
            GuidEq(riid, IID_IDXGISwapChain1) ||
            (GuidEq(riid, IID_IDXGISwapChain2) && m_real2) ||
            (GuidEq(riid, IID_IDXGISwapChain3) && m_real3)) {
            AddRef();
            *ppv = static_cast<IDXGISwapChain3*>(this);
            return S_OK;
        }
        return m_real ? m_real->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    DWORD WINAPI AddRef() override { return (DWORD)AtomicInc(&m_refCount); }
    DWORD WINAPI Release() override {
        LONG r = AtomicDec(&m_refCount);
        if (r == 0) { LogRaw("ShadowFlipSwapChain released (refCount=0)."); delete this; }
        return (DWORD)r;
    }

    // ---- IDXGIObject / IDXGIDeviceSubObject ----
    HRESULT WINAPI SetPrivateData(REFIID Name, UINT DataSize, const void* pData) override { return m_real->SetPrivateData(Name, DataSize, pData); }
    HRESULT WINAPI SetPrivateDataInterface(REFIID Name, const IUnknownExact* pUnknown) override { return m_real->SetPrivateDataInterface(Name, pUnknown); }
    HRESULT WINAPI GetPrivateData(REFIID Name, UINT* pDataSize, void* pData) override { return m_real->GetPrivateData(Name, pDataSize, pData); }
    HRESULT WINAPI GetParent(REFIID riid, void** ppParent) override { return m_real->GetParent(riid, ppParent); }
    HRESULT WINAPI GetDevice(REFIID riid, void** ppDevice) override { return m_real->GetDevice(riid, ppDevice); }

    // ---- IDXGISwapChain ----
    HRESULT WINAPI Present(UINT SyncInterval, UINT Flags) override { return DoPresent(SyncInterval, Flags, nullptr, false); }

    HRESULT WINAPI GetBuffer(UINT Buffer, REFIID riid, void** ppSurface) override {
        if (!ppSurface) return E_POINTER;
        *ppSurface = nullptr;
        EnterCriticalSection(&m_lock);
        HRESULT hr = E_FAIL;
        if (Buffer == 0 && m_shadowTex) hr = m_shadowTex->QueryInterface(riid, ppSurface);
        else if (m_real) hr = m_real->GetBuffer(Buffer, riid, ppSurface);
        LeaveCriticalSection(&m_lock);
        return hr;
    }

    HRESULT WINAPI SetFullscreenState(BOOL Fullscreen, IDXGIOutput* pTarget) override {
        HRESULT hr = m_real->SetFullscreenState(Fullscreen, pTarget);
        if (SUCCEEDED(hr)) m_isFullscreen = Fullscreen;
        return hr;
    }
    HRESULT WINAPI GetFullscreenState(BOOL* pFullscreen, IDXGIOutput** ppTarget) override {
        HRESULT hr = m_real->GetFullscreenState(pFullscreen, ppTarget);
        if (SUCCEEDED(hr) && pFullscreen) m_isFullscreen = *pFullscreen;
        return hr;
    }
    HRESULT WINAPI GetDesc(DXGI_SWAP_CHAIN_DESC* pDesc) override {
        if (!pDesc) return E_POINTER;
        *pDesc = m_origDesc;
        pDesc->Windowed = !m_isFullscreen;
        return S_OK;
    }

    HRESULT WINAPI ResizeBuffers(UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags) override {
        EnterCriticalSection(&m_lock);
        char msg[280];
        wsprintfA(msg, "ResizeBuffers(reqBuf=%u, %ux%u, fmt=%s(%u), flags=0x%x, portal=%d)",
                  BufferCount, Width, Height, FormatName(NewFormat), NewFormat, SwapChainFlags, m_portalActive ? 1 : 0);
        LogRaw(msg);

        // Generic resolution-agnostic Singularity shield: ignore swapped landscape (HxW) or 0x0 auto-resize while Portal is live!
        if ((g_shieldActive || m_portalActive) &&
            ((Width == m_origDesc.BufferDesc.Height && Height == m_origDesc.BufferDesc.Width) ||
             (Width == 0 && Height == 0))) {
            LogRaw("ResizeBuffers: Singularity shield locked shadow dimensions during active portal!");
            LeaveCriticalSection(&m_lock);
            return S_OK;
        }
        // If caller genuinely changes resolution while Portal is active, cleanly tear down Portal first
        if (m_portalActive) {
            LogRaw("ResizeBuffers: genuine resolution change while Portal active -> tearing down Portal cleanly");
            TeardownSingularityPortal();
        }
        if (m_cachedBackRtv) { m_cachedBackRtv->Release(); m_cachedBackRtv = nullptr; }
        if (m_shadowSrv)     { m_shadowSrv->Release();     m_shadowSrv = nullptr; }
        if (m_resolveTex)    { m_resolveTex->Release();    m_resolveTex = nullptr; }
        if (m_shadowTex)     { m_shadowTex->Release();     m_shadowTex = nullptr; }

        DXGI_FORMAT shadowFmt = (NewFormat != DXGI_FORMAT_UNKNOWN) ? NewFormat : m_origDesc.BufferDesc.Format;
        DXGI_FORMAT realFmt   = ToFlipCompatibleFormat(shadowFmt);
        UINT realBufCount = (UINT)g_cfg.bufferCount;
        if (BufferCount > realBufCount) realBufCount = BufferCount;
        UINT realFlags = 0;
        if (m_useWaitable)      realFlags |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        if (m_tearingSupported) realFlags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

        UINT reqW = Width ? Width : m_origDesc.BufferDesc.Width;
        UINT reqH = Height ? Height : m_origDesc.BufferDesc.Height;

        HRESULT hr = m_real->ResizeBuffers(realBufCount, reqW, reqH, realFmt, realFlags);
        if (FAILED(hr)) {
            realFlags &= ~DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
            hr = m_real->ResizeBuffers(realBufCount, reqW, reqH, realFmt, realFlags);
        }
        if (SUCCEEDED(hr)) {
            DXGI_SWAP_CHAIN_DESC1 actual = {};
            m_real->GetDesc1(&actual);
            m_swapW = actual.Width;
            m_swapH = actual.Height;
            m_origDesc.BufferDesc.Width  = actual.Width;
            m_origDesc.BufferDesc.Height = actual.Height;
            m_origDesc.BufferDesc.Format = shadowFmt;
            m_realFormat = actual.Format;

            RebuildCachedBackRtv();
            HRESULT hrTex = CreateShadowTextureAndSrv(actual.Width, actual.Height, shadowFmt, m_origDesc.SampleDesc, m_origDesc.BufferUsage);
            wsprintfA(msg, "ResizeBuffers OK -> swap=%ux%u shadow=%ux%u hrTex=0x%08x", actual.Width, actual.Height, actual.Width, actual.Height, (UINT)hrTex);
            LogRaw(msg);
            if (FAILED(hrTex)) hr = hrTex;
        }
        LeaveCriticalSection(&m_lock);
        return hr;
    }

    HRESULT WINAPI ResizeTarget(const DXGI_MODE_DESC* pNewTargetParameters) override { return m_real->ResizeTarget(pNewTargetParameters); }
    HRESULT WINAPI GetContainingOutput(IDXGIOutput** ppOutput) override { return (m_portalActive && m_portalSc) ? m_portalSc->GetContainingOutput(ppOutput) : m_real->GetContainingOutput(ppOutput); }
    HRESULT WINAPI GetFrameStatistics(DXGI_FRAME_STATISTICS* pStats) override { return (m_portalActive && m_portalSc) ? m_portalSc->GetFrameStatistics(pStats) : m_real->GetFrameStatistics(pStats); }
    HRESULT WINAPI GetLastPresentCount(UINT* pLastPresentCount) override { return (m_portalActive && m_portalSc) ? m_portalSc->GetLastPresentCount(pLastPresentCount) : m_real->GetLastPresentCount(pLastPresentCount); }

    // ---- IDXGISwapChain1..3 ----
    HRESULT WINAPI GetDesc1(DXGI_SWAP_CHAIN_DESC1* pDesc) override { return m_real->GetDesc1(pDesc); }
    HRESULT WINAPI GetFullscreenDesc(DXGI_SWAP_CHAIN_FULLSCREEN_DESC* pDesc) override { return m_real->GetFullscreenDesc(pDesc); }
    HRESULT WINAPI GetHwnd(HWND* pHwnd) override { return m_real->GetHwnd(pHwnd); }
    HRESULT WINAPI GetCoreWindow(REFIID refiid, void** ppUnk) override { return m_real->GetCoreWindow(refiid, ppUnk); }
    HRESULT WINAPI Present1(UINT SyncInterval, UINT PresentFlags, const DXGI_PRESENT_PARAMETERS* pPresentParameters) override { return DoPresent(SyncInterval, PresentFlags, pPresentParameters, true); }
    BOOL    WINAPI IsTemporaryMonoSupported() override { return m_real->IsTemporaryMonoSupported(); }
    HRESULT WINAPI GetRestrictToOutput(IDXGIOutput** ppRestrictToOutput) override { return m_real->GetRestrictToOutput(ppRestrictToOutput); }
    HRESULT WINAPI SetBackgroundColor(const DXGI_RGBA* pColor) override { return m_real->SetBackgroundColor(pColor); }
    HRESULT WINAPI GetBackgroundColor(DXGI_RGBA* pColor) override { return m_real->GetBackgroundColor(pColor); }
    HRESULT WINAPI SetRotation(UINT Rotation) override { return m_real->SetRotation(Rotation); }
    HRESULT WINAPI GetRotation(UINT* pRotation) override { return m_real->GetRotation(pRotation); }
    HRESULT WINAPI SetSourceSize(UINT Width, UINT Height) override { return m_real2 ? m_real2->SetSourceSize(Width, Height) : E_NOINTERFACE; }
    HRESULT WINAPI GetSourceSize(UINT* pWidth, UINT* pHeight) override { return m_real2 ? m_real2->GetSourceSize(pWidth, pHeight) : E_NOINTERFACE; }
    HRESULT WINAPI SetMaximumFrameLatency(UINT MaxLatency) override { return m_real2 ? m_real2->SetMaximumFrameLatency(MaxLatency) : E_NOINTERFACE; }
    HRESULT WINAPI GetMaximumFrameLatency(UINT* pMaxLatency) override { return m_real2 ? m_real2->GetMaximumFrameLatency(pMaxLatency) : E_NOINTERFACE; }
    HANDLE  WINAPI GetFrameLatencyWaitableObject() override { return m_real2 ? m_real2->GetFrameLatencyWaitableObject() : nullptr; }
    HRESULT WINAPI SetMatrixTransform(const DXGI_MATRIX_3X2_F* pMatrix) override { return m_real2 ? m_real2->SetMatrixTransform(pMatrix) : E_NOINTERFACE; }
    HRESULT WINAPI GetMatrixTransform(DXGI_MATRIX_3X2_F* pMatrix) override { return m_real2 ? m_real2->GetMatrixTransform(pMatrix) : E_NOINTERFACE; }
    UINT    WINAPI GetCurrentBackBufferIndex() override { return m_real3 ? m_real3->GetCurrentBackBufferIndex() : 0; }
    HRESULT WINAPI CheckColorSpaceSupport(UINT ColorSpace, UINT* pColorSpaceSupport) override { return m_real3 ? m_real3->CheckColorSpaceSupport(ColorSpace, pColorSpaceSupport) : E_NOINTERFACE; }
    HRESULT WINAPI SetColorSpace1(UINT ColorSpace) override { return m_real3 ? m_real3->SetColorSpace1(ColorSpace) : E_NOINTERFACE; }
    HRESULT WINAPI ResizeBuffers1(UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT Format, UINT SwapChainFlags, const UINT* pCreationNodeMask, IUnknownExact* const* ppPresentQueue) override {
        (void)pCreationNodeMask; (void)ppPresentQueue;
        return ResizeBuffers(BufferCount, Width, Height, Format, SwapChainFlags);
    }

private:
    void TeardownSingularityPortal(const char* reason = "SwapChainDestroy") {
        m_portalActive = false;
        g_portalHwndLive = nullptr;
        g_exoSingularityActive = 0;
        g_exoTearingActive = 0;
        if (m_portalWaitable) { CloseHandle(m_portalWaitable); m_portalWaitable = nullptr; }
        if (m_portalRtv)      { m_portalRtv->Release();        m_portalRtv = nullptr; }
        if (m_portalSc)       { m_portalSc->Release();         m_portalSc = nullptr; }
        if (m_portalParams && m_portalParams->portalHwnd) {
            PostMessageW(m_portalParams->portalHwnd, WM_APP_PORTAL_QUIT, 0, 0);
        }
        if (m_portalThread) {
            WaitForSingleObjectEx(m_portalThread, 2000, FALSE);
            CloseHandle(m_portalThread);
            m_portalThread = nullptr;
        }
        if (m_portalParams) { delete m_portalParams; m_portalParams = nullptr; }
        RemoveUnityShield();
        RestoreDisplayOrientationOnce(reason);
    }

    void MaybeLaunchSingularityPortal() {
        if (m_portalLaunched || g_cfg.pacer != PACER_SINGULARITY || !g_isSinmaiExe) return;
        // Wait while SinMod's Win32 NativeBootWindow (washing-machine drum) is painting on top of Unity;
        // safety valve auto-releases after 5400 frames (~90s) if boot overlay never signals completion.
        if (g_exoBootHold != 0 && m_frameCount < 5400) return;
        UINT minFrames = g_exoBootReleased ? 30u : (UINT)g_cfg.singularityDelayFrames;
        if (m_frameCount < minFrames) return;
        m_portalLaunched = true;

        wchar_t devW[32] = {};
        UINT monRot = DetectMonitorDxgiRotation(m_origDesc.OutputWindow, devW, 32);
        if (monRot != DXGI_MODE_ROTATION_ROTATE90 && monRot != DXGI_MODE_ROTATION_ROTATE270) {
            char msg[160];
            wsprintfA(msg, "Singularity: monitor rot=%u (not portrait 90/270) -> staying on direct scanline", monRot);
            LogRaw(msg);
            return;
        }

        // Compile 0.08ms lossless integer-texel rotation shaders BEFORE unrotating!
        if (!m_rotVS && !CompileRotateShaders(m_device, &m_rotVS, &m_rotPS90, &m_rotPS270)) {
            LogRaw("Singularity: rotation shader compile failed -> aborting portal");
            return;
        }

        m_portalOrigRot = monRot;
        m_portalParams = new PortalThreadParams();
        m_portalParams->unityHwnd = m_origDesc.OutputWindow;
        CopyStrW(m_portalParams->devName, 32, devW);
        m_portalParams->origRot = monRot;
        m_portalParams->wndReady = 0;

        DWORD tid = 0;
        m_portalThread = CreateThread(nullptr, 0, SingularityPortalThreadProc, m_portalParams, 0, &tid);
        if (!m_portalThread) {
            LogRaw("Singularity: CreateThread failed!");
            delete m_portalParams; m_portalParams = nullptr;
        } else {
            char devA[32], msg[200];
            WideToAscii(devW, devA, sizeof(devA));
            wsprintfA(msg, "Singularity: Launched PortalThread T:%u for %s (origRot=%u) at frame %u",
                      (UINT)tid, devA, monRot, m_frameCount);
            LogRaw(msg);
        }
    }

    void MaybeFinalizeSingularitySwapChain() {
        if (m_portalActive || !m_portalParams) return;
        LONG st = m_portalParams->wndReady;
        if (st == 0) return; // Still unrotating & creating hPortalWnd
        if (st < 0) {
            LogRaw("Singularity: PortalThread reported failure -> continuing smoothly on fallback swapchain");
            TeardownSingularityPortal();
            return;
        }

        // Portal HWND is LIVE on rot=1 3840x2160! Create native rot=1 Hardware: Independent Flip SwapChain on RenderThread!
        IUnknownExact* dxgiDev = nullptr;
        IUnknownExact* adapter = nullptr;
        IUnknownExact* fac2 = nullptr;
        if (FAILED(m_device->QueryInterface(IID_IDXGIDevice, (void**)&dxgiDev)) || !dxgiDev) {
            LogRaw("Singularity: failed to acquire IDXGIDevice -> restoring portrait");
            TeardownSingularityPortal();
            return;
        }
        typedef HRESULT (WINAPI* PFN_GetAdapter)(void*, IUnknownExact**);
        typedef HRESULT (WINAPI* PFN_GetParent)(void*, REFIID, void**);
        if (SUCCEEDED(((PFN_GetAdapter)GetVTable(dxgiDev)[7])(dxgiDev, &adapter)) && adapter) {
            ((PFN_GetParent)GetVTable(adapter)[6])(adapter, IID_IDXGIFactory2, (void**)&fac2);
            adapter->Release();
        }
        dxgiDev->Release();
        if (!fac2) { LogRaw("Singularity: failed to acquire IDXGIFactory2 from device"); TeardownSingularityPortal(); return; }

        DXGI_SWAP_CHAIN_DESC1 d1 = {};
        d1.Width       = m_portalParams->portalW;
        d1.Height      = m_portalParams->portalH;
        d1.Format      = DXGI_FORMAT_R8G8B8A8_UNORM;
        d1.Stereo      = FALSE;
        d1.SampleDesc.Count   = 1;
        d1.SampleDesc.Quality = 0;
        d1.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d1.BufferCount = (UINT)g_cfg.bufferCount;
        d1.Scaling     = DXGI_SCALING_NONE;
        d1.SwapEffect  = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        d1.AlphaMode   = DXGI_ALPHA_MODE_IGNORE;
        d1.Flags       = g_cfg.singularityTearing
            ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING
            : DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

        PFN_CreateSwapChainForHwnd fnCreateHwnd = g_origCreateSwapChainForHwnd
            ? g_origCreateSwapChainForHwnd
            : (PFN_CreateSwapChainForHwnd)GetVTable(fac2)[15];

        EnterCriticalSection(&g_cs);
        g_inOurCreateTid = GetCurrentThreadId();
        HRESULT hr = fnCreateHwnd(fac2, m_device, m_portalParams->portalHwnd, &d1, nullptr, nullptr, &m_portalSc);
        g_inOurCreateTid = 0;
        LeaveCriticalSection(&g_cs);
        fac2->Release();

        if (FAILED(hr) || !m_portalSc) {
            char msg[192];
            wsprintfA(msg, "Singularity: CreateSwapChainForHwnd(Portal %ux%u) FAILED hr=0x%08x -> restoring portrait",
                      d1.Width, d1.Height, (UINT)hr);
            LogRaw(msg);
            TeardownSingularityPortal();
            return;
        }

        if (!g_cfg.singularityTearing) {
            IDXGISwapChain2* sc2 = nullptr;
            if (SUCCEEDED(m_portalSc->QueryInterface(IID_IDXGISwapChain2, (void**)&sc2)) && sc2) {
                sc2->SetMaximumFrameLatency((UINT)g_cfg.maxLatency);
                m_portalWaitable = sc2->GetFrameLatencyWaitableObject();
                if (m_portalWaitable && g_cfg.drainInitialToken) {
                    for (int i = 0; i < 4; i++) {
                        if (WaitForSingleObjectEx(m_portalWaitable, 0, FALSE) != 0) break;
                    }
                }
                sc2->Release();
            }
        }

        IUnknownExact* back0 = nullptr;
        if (SUCCEEDED(m_portalSc->GetBuffer(0, IID_ID3D11Texture2D, (void**)&back0)) && back0) {
            ((PFN_D3D11CreateRTV)GetVTable(m_device)[9])(m_device, back0, nullptr, &m_portalRtv);
            back0->Release();
        }

        // Re-bind D3DKMT hardware VBlank handle on the fresh rot=1 DISPLAY5!
        CloseKmtAdapter();
        RefreshKmtMonitorBinding(m_portalParams->portalHwnd, true);

        // Reset stats cleanly so telemetry reflects pure Singularity performance!
        m_hasPrevStat = false;
        m_winFrames = 0; m_sumIntervalUs = 0; m_maxIntervalUs = 0;
        m_gt20 = 0; m_gt25 = 0; m_gt30 = 0;
        m_statSamples = 0; m_statSumQpcUs = 0; m_statMaxQpcUs = 0; m_statGt25 = 0; m_statRefreshSkips = 0;
        m_portalActive = true;

        char msg[260];
        wsprintfA(msg, ">>> PROJECT SINGULARITY ACTIVE! Portal=%ux%u(rot=1) FLIP_DISCARD+SCALING_NONE tear=%d rtv=%d kmt=0x%x <<<",
                  d1.Width, d1.Height, g_cfg.singularityTearing ? 1 : 0, m_portalRtv ? 1 : 0, m_kmtAdapter);
        LogRaw(msg);
    }

    void CloseKmtAdapter() {
        if (m_kmtAdapter && g_fnKmtClose) {
            D3DKMT_CLOSEADAPTER ca = { m_kmtAdapter };
            g_fnKmtClose(&ca);
        }
        m_kmtAdapter = 0; m_kmtVidPn = 0; m_kmtDevName[0] = 0;
    }

    void RefreshKmtMonitorBinding(HWND hwnd, bool forceLog) {
        if (!g_fnKmtOpen || !hwnd) return;
        HMONITOR hm = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (!hm) return;
        MONITORINFOEXW mi = {};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(hm, &mi)) return;
        if (m_kmtAdapter && StrEqNoCaseW(m_kmtDevName, mi.szDevice)) return;

        CloseKmtAdapter();
        D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME oa = {};
        CopyStrW(oa.DeviceName, 32, mi.szDevice);
        LONG st = g_fnKmtOpen(&oa);
        if (st == 0 && oa.hAdapter) {
            m_kmtAdapter = oa.hAdapter;
            m_kmtVidPn   = oa.VidPnSourceId;
            CopyStrW(m_kmtDevName, 32, mi.szDevice);
            m_estPeriodUs = DetectMonitorRefreshPeriodUs(hwnd);
            char devA[32], msg[200];
            WideToAscii(mi.szDevice, devA, sizeof(devA));
            wsprintfA(msg, "Chronos KMT LOCKED: dev=%s hAdapter=0x%x LUID=0x%x VidPn=%u periodUs=%u",
                      devA, m_kmtAdapter, (UINT)oa.AdapterLuid.LowPart, m_kmtVidPn, (UINT)m_estPeriodUs);
            LogRaw(msg);
        } else if (forceLog) {
            char devA[32], msg[200];
            WideToAscii(mi.szDevice, devA, sizeof(devA));
            wsprintfA(msg, "Chronos KMT Open(%s) failed st=0x%08x", devA, (UINT)st);
            LogRaw(msg);
        }
    }

    void RebuildCachedBackRtv() {
        if (m_cachedBackRtv) { m_cachedBackRtv->Release(); m_cachedBackRtv = nullptr; }
        if (!m_real || !m_device) return;
        IUnknownExact* back0 = nullptr;
        if (SUCCEEDED(m_real->GetBuffer(0, IID_ID3D11Texture2D, (void**)&back0)) && back0) {
            ((PFN_D3D11CreateRTV)GetVTable(m_device)[9])(m_device, back0, nullptr, &m_cachedBackRtv);
            back0->Release();
        }
    }

    void EnsureRenderThreadMmcss() {
        if (!g_cfg.rtBoost) return;
        DWORD tid = GetCurrentThreadId();
        if (m_renderThreadBoostedTid == tid) return;
        m_renderThreadBoostedTid = tid;
        if (g_fnAvSetMm) {
            DWORD taskIdx = 0;
            HANDLE hAvrt = g_fnAvSetMm(L"Games", &taskIdx);
            BOOL prOk = (hAvrt && g_fnAvSetPrio) ? g_fnAvSetPrio(hAvrt, 1) : FALSE;
            char msg[160];
            wsprintfA(msg, "RTBoost: RenderThread T:%u MMCSS='Games' handle=%p highPrio=%d", (UINT)tid, hAvrt, prOk ? 1 : 0);
            LogRaw(msg);
        }
    }

    void HighPrecisionDelayUs(int64_t delayUs) {
        if (delayUs <= 0) return;
        LARGE_INTEGER start, now;
        QueryPerformanceCounter(&start);
        int64_t targetTicks = start.QuadPart + (delayUs * g_qpcFreq) / 1000000LL;
        if (m_hiResTimer && delayUs > 800) {
            int64_t sleepUs = delayUs - 600;
            LARGE_INTEGER due;
            due.QuadPart = -(sleepUs * 10LL);
            if (SetWaitableTimer(m_hiResTimer, &due, 0, nullptr, nullptr, FALSE)) {
                WaitForSingleObjectEx(m_hiResTimer, 20, FALSE);
            }
        }
        for (;;) {
            QueryPerformanceCounter(&now);
            if (now.QuadPart >= targetTicks) break;
            if ((targetTicks - now.QuadPart) > (g_qpcFreq / 4000)) SwitchToThread();
            else __asm__ volatile("pause");
        }
    }

    HRESULT CreateShadowTextureAndSrv(UINT w, UINT h, DXGI_FORMAT fmt, DXGI_SAMPLE_DESC sample, UINT usage) {
        if (!m_device) return E_FAIL;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = fmt;
        td.SampleDesc = sample; if (td.SampleDesc.Count < 1) td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | (td.SampleDesc.Count == 1 ? D3D11_BIND_SHADER_RESOURCE : 0);
        (void)usage;
        HRESULT hr = ((PFN_D3D11CreateTexture2D)GetVTable(m_device)[5])(m_device, &td, nullptr, &m_shadowTex);
        if (SUCCEEDED(hr) && m_shadowTex) {
            if (td.SampleDesc.Count == 1) {
                ((PFN_D3D11CreateSRV)GetVTable(m_device)[7])(m_device, m_shadowTex, nullptr, &m_shadowSrv);
            } else {
                // Allocate single-sample resolve intermediate so MSAA scenes still work seamlessly in Singularity!
                D3D11_TEXTURE2D_DESC rd = td;
                rd.Format = ToFlipCompatibleFormat(fmt);
                rd.SampleDesc.Count = 1;
                rd.SampleDesc.Quality = 0;
                rd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                if (SUCCEEDED(((PFN_D3D11CreateTexture2D)GetVTable(m_device)[5])(m_device, &rd, nullptr, &m_resolveTex)) && m_resolveTex) {
                    ((PFN_D3D11CreateSRV)GetVTable(m_device)[7])(m_device, m_resolveTex, nullptr, &m_shadowSrv);
                }
            }
        }
        return hr;
    }

    void BlitRotatedToRtv(IUnknownExact* targetRtv, UINT dstW, UINT dstH, UINT rotMode) {
        if (!targetRtv || !m_shadowSrv || !m_rotVS || !m_rotPS90 || !m_rotPS270) return;

        void** cvt = GetVTable(m_ctx);
        if (m_resolveTex && m_shadowTex && m_origDesc.SampleDesc.Count > 1) {
            ((PFN_D3D11ResolveSubresource)cvt[57])(m_ctx, m_resolveTex, 0, m_shadowTex, 0, m_realFormat);
        }

        IUnknownExact* oldRtvs[8] = {};
        IUnknownExact* oldDsv = nullptr;
        ((PFN_D3D11OMGetRenderTargets)cvt[89])(m_ctx, 8, oldRtvs, &oldDsv);
        IUnknownExact* oldBS = nullptr; float oldBF[4] = {}; UINT oldSM = 0xFFFFFFFFu;
        ((PFN_D3D11OMGetBlendState)cvt[91])(m_ctx, &oldBS, oldBF, &oldSM);
        IUnknownExact* oldDSS = nullptr; UINT oldSR = 0;
        ((PFN_D3D11OMGetDepthStencilState)cvt[92])(m_ctx, &oldDSS, &oldSR);
        IUnknownExact* oldRS = nullptr;
        ((PFN_D3D11RSGetState)cvt[94])(m_ctx, &oldRS);
        D3D11_VIEWPORT oldVps[8] = {}; UINT numVps = 8;
        ((PFN_D3D11RSGetViewports)cvt[95])(m_ctx, &numVps, oldVps);
        RECT oldScissors[8] = {}; UINT numScissors = 8;
        ((PFN_D3D11RSGetScissorRects)cvt[96])(m_ctx, &numScissors, oldScissors);
        IUnknownExact* oldIL = nullptr; ((PFN_D3D11IAGetInputLayout)cvt[78])(m_ctx, &oldIL);
        UINT oldTopo = 0; ((PFN_D3D11IAGetPrimitiveTopology)cvt[83])(m_ctx, &oldTopo);
        IUnknownExact *oldVS = nullptr, *oldPS = nullptr, *oldGS = nullptr, *oldHS = nullptr, *oldDS = nullptr;
        UINT zero = 0;
        ((PFN_D3D11VSGetShader)cvt[76])(m_ctx, &oldVS, nullptr, &zero); zero = 0;
        ((PFN_D3D11PSGetShader)cvt[74])(m_ctx, &oldPS, nullptr, &zero); zero = 0;
        ((PFN_D3D11GSGetShader)cvt[82])(m_ctx, &oldGS, nullptr, &zero); zero = 0;
        ((PFN_D3D11HSGetShader)cvt[98])(m_ctx, &oldHS, nullptr, &zero); zero = 0;
        ((PFN_D3D11DSGetShader)cvt[102])(m_ctx, &oldDS, nullptr, &zero);
        IUnknownExact* oldSrv = nullptr; ((PFN_D3D11PSGetSRV)cvt[73])(m_ctx, 0, 1, &oldSrv);

        ((PFN_D3D11OMSetRenderTargets)cvt[33])(m_ctx, 1, &targetRtv, nullptr);
        float blendZero[4] = { 0, 0, 0, 0 };
        ((PFN_D3D11OMSetBlendState)cvt[35])(m_ctx, nullptr, blendZero, 0xFFFFFFFFu);
        ((PFN_D3D11OMSetDepthStencilState)cvt[36])(m_ctx, nullptr, 0);
        ((PFN_D3D11RSSetState)cvt[43])(m_ctx, nullptr);
        D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)dstW, (float)dstH, 0.0f, 1.0f };
        ((PFN_D3D11RSSetViewports)cvt[44])(m_ctx, 1, &vp);
        ((PFN_D3D11RSSetScissorRects)cvt[45])(m_ctx, 0, nullptr);
        ((PFN_D3D11IASetInputLayout)cvt[17])(m_ctx, nullptr);
        ((PFN_D3D11IASetPrimitiveTopology)cvt[24])(m_ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ((PFN_D3D11VSSetShader)cvt[11])(m_ctx, m_rotVS, nullptr, 0);
        // Empirically proven on DISPLAY5 rot=4 (DMDO_270): PSMain90 maps 2160x3840 -> 3840x2160 upright!
        bool use270 = (rotMode == DXGI_MODE_ROTATION_ROTATE90);
        if (g_cfg.rotateFlip180) use270 = !use270;
        ((PFN_D3D11PSSetShader)cvt[9])(m_ctx, use270 ? m_rotPS270 : m_rotPS90, nullptr, 0);
        ((PFN_D3D11GSSetShader)cvt[23])(m_ctx, nullptr, nullptr, 0);
        ((PFN_D3D11HSSetShader)cvt[60])(m_ctx, nullptr, nullptr, 0);
        ((PFN_D3D11DSSetShader)cvt[64])(m_ctx, nullptr, nullptr, 0);
        ((PFN_D3D11PSSetSRV)cvt[8])(m_ctx, 0, 1, &m_shadowSrv);
        ((PFN_D3D11Draw)cvt[13])(m_ctx, 3, 0);

        IUnknownExact* nullSrv = nullptr;
        ((PFN_D3D11PSSetSRV)cvt[8])(m_ctx, 0, 1, &nullSrv);
        ((PFN_D3D11OMSetRenderTargets)cvt[33])(m_ctx, 8, oldRtvs, oldDsv);
        ((PFN_D3D11PSSetSRV)cvt[8])(m_ctx, 0, 1, &oldSrv);
        ((PFN_D3D11VSSetShader)cvt[11])(m_ctx, oldVS, nullptr, 0);
        ((PFN_D3D11PSSetShader)cvt[9])(m_ctx, oldPS, nullptr, 0);
        ((PFN_D3D11GSSetShader)cvt[23])(m_ctx, oldGS, nullptr, 0);
        ((PFN_D3D11HSSetShader)cvt[60])(m_ctx, oldHS, nullptr, 0);
        ((PFN_D3D11DSSetShader)cvt[64])(m_ctx, oldDS, nullptr, 0);
        ((PFN_D3D11IASetInputLayout)cvt[17])(m_ctx, oldIL);
        ((PFN_D3D11IASetPrimitiveTopology)cvt[24])(m_ctx, oldTopo);
        ((PFN_D3D11RSSetViewports)cvt[44])(m_ctx, numVps, oldVps);
        ((PFN_D3D11RSSetScissorRects)cvt[45])(m_ctx, numScissors, oldScissors);
        ((PFN_D3D11RSSetState)cvt[43])(m_ctx, oldRS);
        ((PFN_D3D11OMSetBlendState)cvt[35])(m_ctx, oldBS, oldBF, oldSM);
        ((PFN_D3D11OMSetDepthStencilState)cvt[36])(m_ctx, oldDSS, oldSR);

        if (oldSrv) oldSrv->Release(); if (oldDS) oldDS->Release(); if (oldHS) oldHS->Release();
        if (oldGS)  oldGS->Release();  if (oldPS) oldPS->Release(); if (oldVS) oldVS->Release();
        if (oldIL)  oldIL->Release();  if (oldRS) oldRS->Release();
        if (oldDSS) oldDSS->Release(); if (oldBS) oldBS->Release(); if (oldDsv) oldDsv->Release();
        for (int i = 0; i < 8; i++) { if (oldRtvs[i]) oldRtvs[i]->Release(); }
    }

    HRESULT DoPresent(UINT syncInterval, UINT flags, const DXGI_PRESENT_PARAMETERS* pParams, bool isPresent1) {
        if (flags & DXGI_PRESENT_TEST) {
            if (m_portalActive && m_portalSc) {
                return m_portalSc->Present(0, DXGI_PRESENT_TEST);
            }
            return isPresent1 ? m_real->Present1(syncInterval, flags, pParams) : m_real->Present(syncInterval, flags);
        }

        EnsureRenderThreadMmcss();

        // Check Singularity Portal lifecycle cleanly on RenderThread
        MaybeLaunchSingularityPortal();
        MaybeFinalizeSingularitySwapChain();

        LARGE_INTEGER tStart;
        QueryPerformanceCounter(&tStart);
        int64_t workUs = (m_lastReturnQpc != 0)
            ? ((tStart.QuadPart - m_lastReturnQpc) * 1000000LL) / g_qpcFreq
            : 4500;
        if (workUs > 0 && workUs < 100000) {
            if (workUs > m_peakWorkUs) m_peakWorkUs = workUs;
            else m_peakWorkUs = (m_peakWorkUs * 63 + workUs) / 64;
            if (workUs > m_estPeriodUs) m_jitCooldown = 4; // Spike detected -> suppress JIT immediately!
        }

        HRESULT hr = S_OK;
        LARGE_INTEGER tFlip = tStart;
        int64_t jitAppliedUs = 0;

        if (m_portalActive && m_portalSc && m_portalRtv) {
            // === PROJECT SINGULARITY HOT PATH: rot=1 HARDWARE INDEPENDENT FLIP ===
            EnterCriticalSection(&m_lock);
            BlitRotatedToRtv(m_portalRtv, m_portalParams->portalW, m_portalParams->portalH, m_portalOrigRot);
            ((PFN_D3D11Flush)GetVTable(m_ctx)[111])(m_ctx);
            LeaveCriticalSection(&m_lock);

            bool minimized = (m_origDesc.OutputWindow && IsIconic(m_origDesc.OutputWindow) != FALSE);
            if (!minimized && g_cfg.singularityTearing && m_kmtAdapter && g_fnKmtWaitVB) {
                D3DKMT_WAITFORVERTICALBLANKEVENT wvb = { m_kmtAdapter, 0, m_kmtVidPn };
                LONG kmtSt = g_fnKmtWaitVB(&wvb);
                if (kmtSt == 0) {
                    if (g_cfg.scanlineOffsetUs > 0) HighPrecisionDelayUs((int64_t)g_cfg.scanlineOffsetUs);
                    hr = m_portalSc->Present(0, DXGI_PRESENT_ALLOW_TEARING);
                    if (FAILED(hr)) {
                        hr = m_portalSc->Present(1, 0);
                    }
                } else {
                    // Display sleeping / Win+L / disconnected: rate-limit rebind & fall back to VSync + Sleep(16) (no 10k FPS spin!)
                    UINT64 nowMs = GetTickCount64();
                    if (nowMs - m_lastKmtRefreshMs >= 500) {
                        m_lastKmtRefreshMs = nowMs;
                        RefreshKmtMonitorBinding(m_portalParams->portalHwnd, false);
                    }
                    hr = m_portalSc->Present(1, 0);
                    if (hr == DXGI_STATUS_OCCLUDED || FAILED(hr)) Sleep(16);
                }
                QueryPerformanceCounter(&tFlip);
                if (g_fnKmtGetSL && m_kmtAdapter) {
                    D3DKMT_GETSCANLINE gs = { m_kmtAdapter, m_kmtVidPn, 0, 0 };
                    if (g_fnKmtGetSL(&gs) == 0) { m_lastFlipSL = gs.ScanLine; m_lastFlipInVB = gs.InVerticalBlank ? 1 : 0; }
                }
            } else {
                hr = m_portalSc->Present(1, 0);
                if (hr == S_OK && !minimized && m_portalWaitable) WaitForSingleObjectEx(m_portalWaitable, 200, FALSE);
                else if (minimized || hr == DXGI_STATUS_OCCLUDED || FAILED(hr)) Sleep(16);
                QueryPerformanceCounter(&tFlip);
            }

            if (hr != S_OK) {
                m_portalBadStreak++;
                UINT64 nowMs = GetTickCount64();
                if (m_portalBadStreak == 1 || (nowMs - m_lastPortalErrLogMs >= 2000)) {
                    m_lastPortalErrLogMs = nowMs;
                    char msg[240];
                    wsprintfA(msg, "Singularity WARN: Portal Present hr=0x%08X streak=%u min=%d tear=%d",
                              (UINT)hr, m_portalBadStreak, minimized ? 1 : 0, g_cfg.singularityTearing ? 1 : 0);
                    LogFlush(msg);
                }
                if (!minimized && hr == DXGI_STATUS_OCCLUDED) {
                    if (m_portalParams && m_portalParams->portalHwnd) {
                        PostMessageW(m_portalParams->portalHwnd, WM_APP_PORTAL_RAISE, 0, 0);
                    }
                    // Keep Unity out of permanent occluded state while Portal self-heals
                    hr = S_OK;
                } else if (!minimized && FAILED(hr) && m_portalBadStreak >= 60) {
                    LogFlush("Singularity RECOVERY: Portal Present failed 60 frames -> falling back to Unity swapchain");
                    TeardownSingularityPortal("PortalPresentFailed");
                    m_portalBadStreak = 0;
                    hr = S_OK;
                }
            } else if (m_portalBadStreak > 0) {
                char msg[160];
                wsprintfA(msg, "Singularity: Portal Present recovered after %u frame(s)", m_portalBadStreak);
                LogFlush(msg);
                m_portalBadStreak = 0;
            }

            // Track exact hardware VBlank period (supports 45 Hz .. 600 Hz!) & apply Adaptive JIT Phase Delay (<= 83 Hz only)
            if (m_lastFlipQpc != 0) {
                int64_t ivUs = ((tFlip.QuadPart - m_lastFlipQpc) * 1000000LL) / g_qpcFreq;
                if (ivUs > 1500 && ivUs < 22000) m_estPeriodUs = (m_estPeriodUs * 15 + ivUs) / 16;
            }
            if (m_jitCooldown > 0) {
                m_jitCooldown--;
            } else if (hr == S_OK && !minimized && m_estPeriodUs >= 12000 && g_cfg.jitMarginMs > 0 && g_cfg.jitMaxDelayMs > 0) {
                int64_t safeBudget = m_estPeriodUs - m_peakWorkUs - (int64_t)g_cfg.jitMarginMs * 1000LL;
                int64_t maxJitUs   = (int64_t)g_cfg.jitMaxDelayMs * 1000LL;
                if (safeBudget > 500) {
                    if (safeBudget > maxJitUs) safeBudget = maxJitUs;
                    jitAppliedUs = safeBudget;
                    HighPrecisionDelayUs(jitAppliedUs);
                }
            }
        } else {
            // === PRE-SINGULARITY BOOT / FALLBACK PATH ===
            EnterCriticalSection(&m_lock);
            if (m_shadowTex && m_ctx) {
                IUnknownExact* realBack = nullptr;
                if (SUCCEEDED(m_real->GetBuffer(0, IID_ID3D11Texture2D, (void**)&realBack)) && realBack) {
                    if (m_origDesc.SampleDesc.Count > 1) {
                        ((PFN_D3D11ResolveSubresource)GetVTable(m_ctx)[57])(m_ctx, realBack, 0, m_shadowTex, 0, m_realFormat);
                    } else {
                        ((PFN_D3D11CopyResource)GetVTable(m_ctx)[47])(m_ctx, realBack, m_shadowTex);
                    }
                    realBack->Release();
                }
            }
            LeaveCriticalSection(&m_lock);

            bool minimized = (m_origDesc.OutputWindow && IsIconic(m_origDesc.OutputWindow) != FALSE);
            if (!minimized && g_cfg.pacer == PACER_SCANLINE && m_tearingSupported && !m_isFullscreen && g_fnKmtWaitVB) {
                // === LANDSCAPE DIRECT-SCANLINE HOT PATH: Hardware VBlank + ALLOW_TEARING + Adaptive JIT ===
                if (!m_kmtAdapter) {
                    UINT64 nowMs = GetTickCount64();
                    if (nowMs - m_lastKmtRefreshMs >= 500) {
                        m_lastKmtRefreshMs = nowMs;
                        RefreshKmtMonitorBinding(m_origDesc.OutputWindow, false);
                    }
                }
                if (m_kmtAdapter) {
                    ((PFN_D3D11Flush)GetVTable(m_ctx)[111])(m_ctx);
                    D3DKMT_WAITFORVERTICALBLANKEVENT wvb = { m_kmtAdapter, 0, m_kmtVidPn };
                    LONG kmtSt = g_fnKmtWaitVB(&wvb);
                    if (kmtSt == 0) {
                        if (g_cfg.scanlineOffsetUs > 0) HighPrecisionDelayUs((int64_t)g_cfg.scanlineOffsetUs);
                        hr = m_real->Present(0, DXGI_PRESENT_ALLOW_TEARING);
                    } else {
                        UINT64 nowMs = GetTickCount64();
                        if (nowMs - m_lastKmtRefreshMs >= 500) {
                            m_lastKmtRefreshMs = nowMs;
                            RefreshKmtMonitorBinding(m_origDesc.OutputWindow, false);
                        }
                        hr = m_real->Present(1, 0);
                        if (hr == DXGI_STATUS_OCCLUDED || FAILED(hr)) Sleep(16);
                    }
                    QueryPerformanceCounter(&tFlip);
                    if (m_lastFlipQpc != 0) {
                        int64_t ivUs = ((tFlip.QuadPart - m_lastFlipQpc) * 1000000LL) / g_qpcFreq;
                        if (ivUs > 1500 && ivUs < 22000) m_estPeriodUs = (m_estPeriodUs * 15 + ivUs) / 16;
                    }
                    if (m_jitCooldown > 0) {
                        m_jitCooldown--;
                    } else if (hr == S_OK && m_estPeriodUs >= 12000 && g_cfg.jitMarginMs > 0 && g_cfg.jitMaxDelayMs > 0) {
                        int64_t safeBudget = m_estPeriodUs - m_peakWorkUs - (int64_t)g_cfg.jitMarginMs * 1000LL;
                        int64_t maxJitUs   = (int64_t)g_cfg.jitMaxDelayMs * 1000LL;
                        if (safeBudget > 500) {
                            if (safeBudget > maxJitUs) safeBudget = maxJitUs;
                            jitAppliedUs = safeBudget;
                            HighPrecisionDelayUs(jitAppliedUs);
                        }
                    }
                } else {
                    hr = isPresent1 ? m_real->Present1(1, flags & ~DXGI_PRESENT_ALLOW_TEARING, pParams)
                                    : m_real->Present(1, flags & ~DXGI_PRESENT_ALLOW_TEARING);
                    if (hr == DXGI_STATUS_OCCLUDED || FAILED(hr)) Sleep(16);
                    QueryPerformanceCounter(&tFlip);
                }
            } else {
                UINT effSync = (g_cfg.pacer == PACER_NATIVE) ? syncInterval : (UINT)(g_cfg.syncOverride >= 0 ? g_cfg.syncOverride : (int)syncInterval);
                UINT effFlags = flags & ~DXGI_PRESENT_ALLOW_TEARING;
                if (!minimized && effSync == 0 && m_tearingSupported && !m_isFullscreen) effFlags |= DXGI_PRESENT_ALLOW_TEARING;
                hr = isPresent1 ? m_real->Present1(minimized ? 1 : effSync, effFlags, pParams) : m_real->Present(minimized ? 1 : effSync, effFlags);
                if (hr == S_OK && !minimized && m_useWaitable && m_waitable) WaitForSingleObjectEx(m_waitable, 200, FALSE);
                else if (minimized || hr == DXGI_STATUS_OCCLUDED || FAILED(hr)) Sleep(16);
                QueryPerformanceCounter(&tFlip);
            }
        }

        LARGE_INTEGER tEnd;
        QueryPerformanceCounter(&tEnd);

        m_frameCount++;
        g_exoPresentCount      = m_frameCount;
        g_exoLastJitUs         = (UINT32)(jitAppliedUs > 0 ? jitAppliedUs : 0);
        g_exoSingularityActive = m_portalActive ? 1 : 0;
        g_exoTearingActive     = ((m_portalActive && g_cfg.singularityTearing) ||
                                  (g_cfg.pacer == PACER_SCANLINE && m_tearingSupported && !m_isFullscreen && m_kmtAdapter != 0)) ? 1 : 0;
        if (m_frameCount == 1) {
            char msg[200];
            wsprintfA(msg, "First Present OK! pacer=%s hr=0x%08x (Singularity portal triggers at frame %d)",
                      PacerName(g_cfg.pacer), (UINT)hr, g_cfg.singularityDelayFrames);
            LogRaw(msg);
        }

        if (m_lastFlipQpc != 0) {
            int64_t ivUs = ((tFlip.QuadPart - m_lastFlipQpc) * 1000000LL) / g_qpcFreq;
            m_winFrames++;
            m_sumWorkUs += workUs;
            m_sumJitUs += jitAppliedUs;
            m_sumIntervalUs += ivUs;
            if (ivUs > m_maxIntervalUs) m_maxIntervalUs = ivUs;
            if (ivUs > 20000) m_gt20++;
            if (ivUs > 25000) m_gt25++;
            if (ivUs > 30000) m_gt30++;
        }
        m_lastFlipQpc   = tFlip.QuadPart;
        m_lastReturnQpc = tEnd.QuadPart;

        if (g_cfg.debugStats) {
            IDXGISwapChain1* activeSc = (m_portalActive && m_portalSc) ? m_portalSc : m_real;
            DXGI_FRAME_STATISTICS st = {};
            if (SUCCEEDED(activeSc->GetFrameStatistics(&st)) && st.SyncQPCTime.QuadPart > 0) {
                if (m_hasPrevStat && st.PresentCount > m_prevPresentCount && st.SyncQPCTime.QuadPart > m_prevSyncQpc) {
                    UINT dPres = st.PresentCount - m_prevPresentCount;
                    UINT dSync = st.SyncRefreshCount - m_prevSyncRefresh;
                    int64_t qpcUs = ((st.SyncQPCTime.QuadPart - m_prevSyncQpc) * 1000000LL) / g_qpcFreq;
                    if (dPres == 1 && qpcUs > 0 && qpcUs < 500000) {
                        m_statSamples++; m_statSumQpcUs += qpcUs;
                        if (qpcUs > m_statMaxQpcUs) m_statMaxQpcUs = qpcUs;
                        if (qpcUs > 25000) m_statGt25++;
                        if (dSync > 1) m_statRefreshSkips += (dSync - 1);
                    }
                }
                m_hasPrevStat = true;
                m_prevPresentCount = st.PresentCount;
                m_prevSyncRefresh  = st.SyncRefreshCount;
                m_prevSyncQpc      = st.SyncQPCTime.QuadPart;
            }

            if (m_winFrames >= 300) {
                UINT avgIv   = (UINT)(m_sumIntervalUs / m_winFrames);
                UINT avgWork = (UINT)(m_sumWorkUs / m_winFrames);
                UINT avgJit  = (UINT)(m_sumJitUs / m_winFrames);
                UINT avgQpc  = m_statSamples ? (UINT)(m_statSumQpcUs / m_statSamples) : 0;

                char outDev[32] = "?"; UINT outRot = 0;
                IDXGIOutput* out = nullptr;
                if (SUCCEEDED(activeSc->GetContainingOutput(&out)) && out) {
                    DXGI_OUTPUT_DESC od = {};
                    if (SUCCEEDED(out->GetDesc(&od))) { WideToAscii(od.DeviceName, outDev, sizeof(outDev)); outRot = od.Rotation; }
                    out->Release();
                }

                const char* pTag = m_portalActive ? (g_cfg.singularityTearing ? "SG-T" : "SG-V") : "BOOT";
                char msg[448];
                wsprintfA(msg,
                    "Stats[%u f] %s out=%s(rot=%u) | flip avg=%u.%ums max=%u.%ums (>20:%u >25:%u >30:%u) | work=%u.%ums jit=%u.%ums sl=%u(vb=%u) | hwStat(n=%u) avg=%u.%ums max=%u.%ums >25:%u skips:%u",
                    m_frameCount, pTag, outDev, outRot,
                    avgIv / 1000, (avgIv % 1000) / 100,
                    (UINT)(m_maxIntervalUs / 1000), (UINT)((m_maxIntervalUs % 1000) / 100),
                    m_gt20, m_gt25, m_gt30,
                    avgWork / 1000, (avgWork % 1000) / 100,
                    avgJit / 1000, (avgJit % 1000) / 100,
                    m_lastFlipSL, m_lastFlipInVB,
                    m_statSamples, avgQpc / 1000, (avgQpc % 1000) / 100,
                    (UINT)(m_statMaxQpcUs / 1000), (UINT)((m_statMaxQpcUs % 1000) / 100),
                    m_statGt25, m_statRefreshSkips);
                LogRaw(msg);

                m_winFrames = 0; m_sumPresentUs = 0; m_sumWorkUs = 0; m_sumJitUs = 0;
                m_sumIntervalUs = 0; m_maxIntervalUs = 0; m_gt20 = 0; m_gt25 = 0; m_gt30 = 0;
                m_statSamples = 0; m_statSumQpcUs = 0; m_statMaxQpcUs = 0; m_statGt25 = 0; m_statRefreshSkips = 0;
            }
        } else if (m_winFrames >= 300) {
            m_winFrames = 0; m_sumPresentUs = 0; m_sumWorkUs = 0; m_sumJitUs = 0;
            m_sumIntervalUs = 0; m_maxIntervalUs = 0; m_gt20 = 0; m_gt25 = 0; m_gt30 = 0;
        }

        return hr;
    }

    volatile LONG       m_refCount;
    CRITICAL_SECTION    m_lock;
    IDXGISwapChain1*    m_real;
    IDXGISwapChain2*    m_real2;
    IDXGISwapChain3*    m_real3;
    IUnknownExact*      m_device;
    IUnknownExact*      m_ctx;
    IUnknownExact*      m_shadowTex;
    IUnknownExact*      m_resolveTex;
    IUnknownExact*      m_shadowSrv;
    IUnknownExact*      m_cachedBackRtv;
    IUnknownExact*      m_rotVS;
    IUnknownExact*      m_rotPS90;
    IUnknownExact*      m_rotPS270;
    UINT                m_swapW;
    UINT                m_swapH;
    DXGI_SWAP_CHAIN_DESC m_origDesc;
    DXGI_FORMAT         m_realFormat;
    bool                m_tearingSupported;
    bool                m_useWaitable;
    HANDLE              m_waitable;
    HANDLE              m_hiResTimer;
    BOOL                m_isFullscreen;

    // Singularity Twin-HWND Portal state
    PortalThreadParams* m_portalParams;
    HANDLE              m_portalThread;
    IDXGISwapChain1*    m_portalSc;
    IUnknownExact*      m_portalRtv;
    HANDLE              m_portalWaitable;
    bool                m_portalActive;
    bool                m_portalLaunched;
    UINT                m_portalOrigRot;
    UINT                m_portalBadStreak;
    UINT64              m_lastPortalErrLogMs;

    UINT    m_kmtAdapter;
    UINT    m_kmtVidPn;
    UINT64  m_lastKmtRefreshMs;
    wchar_t m_kmtDevName[32];
    DWORD   m_renderThreadBoostedTid;

    UINT    m_frameCount;
    int64_t m_lastFlipQpc;
    int64_t m_lastReturnQpc;
    int64_t m_estPeriodUs;
    int64_t m_peakWorkUs;
    int     m_jitCooldown;
    UINT    m_winFrames;
    int64_t m_sumPresentUs;
    int64_t m_sumWorkUs;
    int64_t m_sumJitUs;
    int64_t m_sumIntervalUs;
    int64_t m_maxIntervalUs;
    UINT    m_gt20, m_gt25, m_gt30;
    UINT    m_lastFlipSL, m_lastFlipInVB;

    bool    m_hasPrevStat;
    UINT    m_prevSyncRefresh, m_prevPresentCount;
    int64_t m_prevSyncQpc;
    UINT    m_statSamples;
    int64_t m_statSumQpcUs, m_statMaxQpcUs;
    UINT    m_statGt25, m_statRefreshSkips;
};

// ----------------------------------------------------------------------------
// Factory Hooks
// ----------------------------------------------------------------------------
static bool CheckTearingSupport(void* pFactory) {
    if (!g_cfg.allowTearing || !pFactory) return false;
    IUnknownExact* f5 = nullptr;
    if (SUCCEEDED(((IUnknownExact*)pFactory)->QueryInterface(IID_IDXGIFactory5, (void**)&f5)) && f5) {
        BOOL allow = FALSE;
        HRESULT hr = ((PFN_CheckFeatureSupport)GetVTable(f5)[28])(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow));
        f5->Release();
        return SUCCEEDED(hr) && allow != FALSE;
    }
    return false;
}

static void LogWindowGeometry(HWND hwnd) {
    if (!hwnd) return;
    RECT wr = {}, cr = {}; GetWindowRect(hwnd, &wr); GetClientRect(hwnd, &cr);
    char devA[32] = "?";
    HMONITOR hm = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi = {}; mi.cbSize = sizeof(mi);
    if (hm && GetMonitorInfoW(hm, &mi)) WideToAscii(mi.szDevice, devA, sizeof(devA));
    char msg[320];
    wsprintfA(msg, "HWND=%p mon=%s(%dx%d@%d,%d) winRect=[%d,%d,%d,%d] client=%dx%d",
              hwnd, devA,
              mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
              mi.rcMonitor.left, mi.rcMonitor.top,
              wr.left, wr.top, wr.right, wr.bottom,
              cr.right - cr.left, cr.bottom - cr.top);
    LogRaw(msg);
}

static HRESULT CreateUpgradedFlipSwapChain(
    void* pFactory, IUnknownExact* pDevice, HWND hWnd,
    const DXGI_SWAP_CHAIN_DESC& origDesc, IDXGISwapChain1** ppOutWrapper)
{
    char msg[384];
    IUnknownExact *d3dDev = nullptr, *factory2 = nullptr;
    if (FAILED(pDevice->QueryInterface(IID_ID3D11Device, (void**)&d3dDev)) || !d3dDev ||
        FAILED(((IUnknownExact*)pFactory)->QueryInterface(IID_IDXGIFactory2, (void**)&factory2)) || !factory2) {
        if (d3dDev) d3dDev->Release();
        if (factory2) factory2->Release();
        return E_FAIL;
    }

    // Ensure Layer-1 WASAPI Audio Exoskeleton hook is armed BEFORE CRIWare initializes audio!
    if (g_isSinmaiExe && g_cfg.audioMode != EXO_AUDIO_OFF) {
        ExoAudioEnsureReady(150);
    }

    // Behavioral Fingerprinting: promote Unity's UI / Judge thread (CreateSwapChain caller) to MMCSS "Games" High!
    if (g_cfg.rtBoost && g_fnAvSetMm) {
        static volatile DWORD s_uiBoostedTid = 0;
        DWORD tid = GetCurrentThreadId();
        if (s_uiBoostedTid != tid) {
            s_uiBoostedTid = tid;
            DWORD idx = 0;
            HANDLE h = g_fnAvSetMm(L"Games", &idx);
            BOOL pr = (h && g_fnAvSetPrio) ? g_fnAvSetPrio(h, 1) : FALSE;
            wsprintfA(msg, "RTBoost: UI/JudgeThread T:%u MMCSS='Games' handle=%p highPrio=%d (pure Layer-1!)",
                      (UINT)tid, h, pr ? 1 : 0);
            LogRaw(msg);
        }
    }

    bool tearingOk = CheckTearingSupport(pFactory);
    DXGI_FORMAT realFmt = ToFlipCompatibleFormat(origDesc.BufferDesc.Format);
    UINT w = origDesc.BufferDesc.Width, h = origDesc.BufferDesc.Height;
    if (w == 0 || h == 0) {
        RECT cr = {};
        if (GetClientRect(hWnd, &cr)) { if (w == 0) w = (UINT)(cr.right - cr.left); if (h == 0) h = (UINT)(cr.bottom - cr.top); }
    }

    bool wantWaitable = g_cfg.useWaitable;
    DXGI_SWAP_CHAIN_DESC1 d1 = {};
    d1.Width = w; d1.Height = h; d1.Format = realFmt; d1.SampleDesc.Count = 1;
    d1.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d1.BufferCount = (UINT)g_cfg.bufferCount;
    d1.Scaling     = DXGI_SCALING_STRETCH;
    d1.SwapEffect  = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d1.AlphaMode   = DXGI_ALPHA_MODE_IGNORE;
    d1.Flags       = 0;
    if (wantWaitable) d1.Flags |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (tearingOk)    d1.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

    PFN_CreateSwapChainForHwnd fnCreateHwnd = g_origCreateSwapChainForHwnd
        ? g_origCreateSwapChainForHwnd : (PFN_CreateSwapChainForHwnd)GetVTable(factory2)[15];

    IDXGISwapChain1* realSc = nullptr;
    EnterCriticalSection(&g_cs);
    g_inOurCreateTid = GetCurrentThreadId();
    HRESULT hr = fnCreateHwnd(factory2, pDevice, hWnd, &d1, nullptr, nullptr, &realSc);
    if (FAILED(hr) && tearingOk) {
        tearingOk = false; d1.Flags &= ~DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        hr = fnCreateHwnd(factory2, pDevice, hWnd, &d1, nullptr, nullptr, &realSc);
    }
    bool waitableActive = wantWaitable;
    if (FAILED(hr) && waitableActive) {
        waitableActive = false; d1.Flags &= ~DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        hr = fnCreateHwnd(factory2, pDevice, hWnd, &d1, nullptr, nullptr, &realSc);
    }
    g_inOurCreateTid = 0;
    LeaveCriticalSection(&g_cs);
    factory2->Release();

    if (FAILED(hr) || !realSc) { d3dDev->Release(); return hr; }

    HANDLE hWait = nullptr;
    if (waitableActive) {
        IDXGISwapChain2* sc2 = nullptr;
        if (SUCCEEDED(realSc->QueryInterface(IID_IDXGISwapChain2, (void**)&sc2)) && sc2) {
            sc2->SetMaximumFrameLatency((UINT)g_cfg.maxLatency);
            hWait = sc2->GetFrameLatencyWaitableObject();
            sc2->Release();
        }
        if (!hWait) waitableActive = false;
    }

    DXGI_SWAP_CHAIN_DESC1 actual = {};
    realSc->GetDesc1(&actual);

    IUnknownExact* d3dCtx = nullptr;
    ((PFN_D3D11GetImmediateContext)GetVTable(d3dDev)[40])(d3dDev, &d3dCtx);

    D3D11_TEXTURE2D_DESC td = {};
    td.Width = actual.Width; td.Height = actual.Height; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = (origDesc.BufferDesc.Format != DXGI_FORMAT_UNKNOWN) ? origDesc.BufferDesc.Format : actual.Format;
    td.SampleDesc = origDesc.SampleDesc; if (td.SampleDesc.Count < 1) td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | (td.SampleDesc.Count == 1 ? D3D11_BIND_SHADER_RESOURCE : 0);

    IUnknownExact *shadowTex = nullptr, *resolveTex = nullptr, *shadowSrv = nullptr;
    HRESULT hrTex = ((PFN_D3D11CreateTexture2D)GetVTable(d3dDev)[5])(d3dDev, &td, nullptr, &shadowTex);
    if (SUCCEEDED(hrTex) && shadowTex) {
        if (td.SampleDesc.Count == 1) {
            ((PFN_D3D11CreateSRV)GetVTable(d3dDev)[7])(d3dDev, shadowTex, nullptr, &shadowSrv);
        } else {
            D3D11_TEXTURE2D_DESC rd = td;
            rd.Format = actual.Format;
            rd.SampleDesc.Count = 1;
            rd.SampleDesc.Quality = 0;
            rd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (SUCCEEDED(((PFN_D3D11CreateTexture2D)GetVTable(d3dDev)[5])(d3dDev, &rd, nullptr, &resolveTex)) && resolveTex) {
                ((PFN_D3D11CreateSRV)GetVTable(d3dDev)[7])(d3dDev, resolveTex, nullptr, &shadowSrv);
            }
        }
    }
    if (FAILED(hrTex) || !shadowTex || !d3dCtx) {
        if (shadowSrv) shadowSrv->Release(); if (resolveTex) resolveTex->Release(); if (shadowTex) shadowTex->Release();
        if (hWait) CloseHandle(hWait); realSc->Release();
        if (d3dCtx) d3dCtx->Release(); d3dDev->Release();
        return FAILED(hrTex) ? hrTex : E_FAIL;
    }

    DXGI_SWAP_CHAIN_DESC savedOrig = origDesc;
    savedOrig.BufferDesc.Width  = actual.Width;
    savedOrig.BufferDesc.Height = actual.Height;
    savedOrig.BufferDesc.Format = td.Format;
    savedOrig.OutputWindow      = hWnd;

    auto* wrapper = new ShadowFlipSwapChain(
        realSc, d3dDev, d3dCtx, shadowTex, resolveTex, shadowSrv,
        nullptr, nullptr, nullptr, DXGI_MODE_ROTATION_IDENTITY, actual.Width, actual.Height,
        savedOrig, actual.Format, tearingOk, waitableActive, hWait);

    d3dCtx->Release();
    d3dDev->Release();
    *ppOutWrapper = static_cast<IDXGISwapChain1*>(wrapper);
    g_exoVideoActive = 1;

    wsprintfA(msg, "UPGRADED v5.3 OK! bootSwap=%ux%u bufs=%u fmt=%s pacer=%s",
              actual.Width, actual.Height, actual.BufferCount, FormatName(actual.Format), PacerName(g_cfg.pacer));
    LogRaw(msg);
    return S_OK;
}

static HRESULT WINAPI Hooked_CreateSwapChain(void* pFactory, IUnknownExact* pDevice, DXGI_SWAP_CHAIN_DESC* pDesc, IDXGISwapChain** ppSwapChain) {
    if (!pDesc || !ppSwapChain || !pDevice || !g_targetProcess) return g_origCreateSwapChain(pFactory, pDevice, pDesc, ppSwapChain);
    LogWindowGeometry(pDesc->OutputWindow);
    if (!g_cfg.enableFlip || !pDesc->Windowed) return g_origCreateSwapChain(pFactory, pDevice, pDesc, ppSwapChain);
    IDXGISwapChain1* wrapper = nullptr;
    if (SUCCEEDED(CreateUpgradedFlipSwapChain(pFactory, pDevice, pDesc->OutputWindow, *pDesc, &wrapper)) && wrapper) {
        *ppSwapChain = static_cast<IDXGISwapChain*>(wrapper);
        return S_OK;
    }
    return g_origCreateSwapChain(pFactory, pDevice, pDesc, ppSwapChain);
}

static HRESULT WINAPI Hooked_CreateSwapChainForHwnd(
    void* pFactory, IUnknownExact* pDevice, HWND hWnd,
    const DXGI_SWAP_CHAIN_DESC1* pDesc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* pFullscreenDesc,
    IDXGIOutput* pRestrictToOutput, IDXGISwapChain1** ppSwapChain)
{
    if (g_inOurCreateTid == GetCurrentThreadId() || !g_targetProcess || !pDesc || !ppSwapChain || !pDevice) {
        return g_origCreateSwapChainForHwnd(pFactory, pDevice, hWnd, pDesc, pFullscreenDesc, pRestrictToOutput, ppSwapChain);
    }
    BOOL windowed = (pFullscreenDesc == nullptr || pFullscreenDesc->Windowed != FALSE) ? TRUE : FALSE;
    char msg[260];
    wsprintfA(msg, "CreateSwapChainForHwnd REQ: %ux%u fmt=%s msaa=%u win=%d eff=%s hwnd=%p",
              pDesc->Width, pDesc->Height, FormatName(pDesc->Format), pDesc->SampleDesc.Count,
              windowed, SwapEffectName(pDesc->SwapEffect), hWnd);
    LogRaw(msg);
    LogWindowGeometry(hWnd);

    if (!g_cfg.enableFlip || !windowed) {
        return g_origCreateSwapChainForHwnd(pFactory, pDevice, hWnd, pDesc, pFullscreenDesc, pRestrictToOutput, ppSwapChain);
    }
    DXGI_SWAP_CHAIN_DESC compat = {};
    compat.BufferDesc.Width = pDesc->Width; compat.BufferDesc.Height = pDesc->Height; compat.BufferDesc.Format = pDesc->Format;
    compat.SampleDesc = pDesc->SampleDesc; compat.BufferUsage = pDesc->BufferUsage; compat.BufferCount = pDesc->BufferCount;
    compat.OutputWindow = hWnd; compat.Windowed = TRUE; compat.SwapEffect = pDesc->SwapEffect; compat.Flags = pDesc->Flags;

    IDXGISwapChain1* wrapper = nullptr;
    if (SUCCEEDED(CreateUpgradedFlipSwapChain(pFactory, pDevice, hWnd, compat, &wrapper)) && wrapper) {
        *ppSwapChain = wrapper;
        return S_OK;
    }
    return g_origCreateSwapChainForHwnd(pFactory, pDevice, hWnd, pDesc, pFullscreenDesc, pRestrictToOutput, ppSwapChain);
}

static void PatchFactoryVTable(void* pFactory) {
    if (!pFactory || !g_targetProcess) return;
    EnterCriticalSection(&g_cs);
    void** vt = GetVTable(pFactory);
    if (vt && vt[10] != (void*)&Hooked_CreateSwapChain) {
        DWORD oldProt = 0;
        if (VirtualProtect(&vt[10], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProt)) {
            if (!g_origCreateSwapChain) g_origCreateSwapChain = (PFN_CreateSwapChain)vt[10];
            vt[10] = (void*)&Hooked_CreateSwapChain;
            VirtualProtect(&vt[10], sizeof(void*), oldProt, &oldProt);
        }
    }
    IUnknownExact* f2 = nullptr;
    if (SUCCEEDED(((IUnknownExact*)pFactory)->QueryInterface(IID_IDXGIFactory2, (void**)&f2)) && f2) {
        void** vt2 = GetVTable(f2);
        if (vt2 && vt2[15] != (void*)&Hooked_CreateSwapChainForHwnd) {
            DWORD oldProt = 0;
            if (VirtualProtect(&vt2[15], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProt)) {
                if (!g_origCreateSwapChainForHwnd) g_origCreateSwapChainForHwnd = (PFN_CreateSwapChainForHwnd)vt2[15];
                vt2[15] = (void*)&Hooked_CreateSwapChainForHwnd;
                VirtualProtect(&vt2[15], sizeof(void*), oldProt, &oldProt);
            }
        }
        f2->Release();
    }
    LeaveCriticalSection(&g_cs);
}

typedef HRESULT (WINAPI* PFN_CreateDXGIFactory)(REFIID riid, void** ppFactory);
typedef HRESULT (WINAPI* PFN_CreateDXGIFactory2)(UINT Flags, REFIID riid, void** ppFactory);

extern "C" HRESULT WINAPI _hook_CreateDXGIFactory(REFIID riid, void** ppFactory) {
    EnsureRealDxgiLoaded();
    if (!g_orig_CreateDXGIFactory) return E_FAIL;
    HRESULT hr = ((PFN_CreateDXGIFactory)g_orig_CreateDXGIFactory)(riid, ppFactory);
    if (SUCCEEDED(hr) && ppFactory && *ppFactory) PatchFactoryVTable(*ppFactory);
    return hr;
}
extern "C" HRESULT WINAPI _hook_CreateDXGIFactory1(REFIID riid, void** ppFactory) {
    EnsureRealDxgiLoaded();
    if (!g_orig_CreateDXGIFactory1) return E_FAIL;
    HRESULT hr = ((PFN_CreateDXGIFactory)g_orig_CreateDXGIFactory1)(riid, ppFactory);
    if (SUCCEEDED(hr) && ppFactory && *ppFactory) PatchFactoryVTable(*ppFactory);
    return hr;
}
extern "C" HRESULT WINAPI _hook_CreateDXGIFactory2(UINT Flags, REFIID riid, void** ppFactory) {
    EnsureRealDxgiLoaded();
    if (!g_orig_CreateDXGIFactory2) return E_FAIL;
    HRESULT hr = ((PFN_CreateDXGIFactory2)g_orig_CreateDXGIFactory2)(Flags, riid, ppFactory);
    if (SUCCEEDED(hr) && ppFactory && *ppFactory) PatchFactoryVTable(*ppFactory);
    return hr;
}

#define DEFINE_FWD(name) \
    extern "C" __attribute__((naked)) void _fwd_##name() { \
        __asm__ volatile( \
            "mov rax, qword ptr [rip + g_orig_" #name "]\n" \
            "test rax, rax\n" \
            "jnz 1f\n" \
            "push rcx\n" "push rdx\n" "push r8\n" "push r9\n" \
            "sub rsp, 104\n" \
            "movdqa xmmword ptr [rsp + 32], xmm0\n" \
            "movdqa xmmword ptr [rsp + 48], xmm1\n" \
            "movdqa xmmword ptr [rsp + 64], xmm2\n" \
            "movdqa xmmword ptr [rsp + 80], xmm3\n" \
            "call EnsureRealDxgiLoaded\n" \
            "movdqa xmm0, xmmword ptr [rsp + 32]\n" \
            "movdqa xmm1, xmmword ptr [rsp + 48]\n" \
            "movdqa xmm2, xmmword ptr [rsp + 64]\n" \
            "movdqa xmm3, xmmword ptr [rsp + 80]\n" \
            "add rsp, 104\n" \
            "pop r9\n" "pop r8\n" "pop rdx\n" "pop rcx\n" \
            "mov rax, qword ptr [rip + g_orig_" #name "]\n" \
            "test rax, rax\n" \
            "jz 2f\n" \
            "1:\n" "jmp rax\n" \
            "2:\n" "mov eax, 0x80004001\n" "ret\n" \
        ); \
    }

DEFINE_FWD(ApplyCompatResolutionQuirking)
DEFINE_FWD(CompatString)
DEFINE_FWD(CompatValue)
DEFINE_FWD(DXGIDumpJournal)
DEFINE_FWD(PIXBeginCapture)
DEFINE_FWD(PIXEndCapture)
DEFINE_FWD(PIXGetCaptureState)
DEFINE_FWD(SetAppCompatStringPointer)
DEFINE_FWD(UpdateHMDEmulationStatus)
DEFINE_FWD(DXGID3D10CreateDevice)
DEFINE_FWD(DXGID3D10CreateLayeredDevice)
DEFINE_FWD(DXGID3D10GetLayeredDeviceSize)
DEFINE_FWD(DXGID3D10RegisterLayers)
DEFINE_FWD(DXGIDeclareAdapterRemovalSupport)
DEFINE_FWD(DXGIDisableVBlankVirtualization)
DEFINE_FWD(DXGIGetDebugInterface1)
DEFINE_FWD(DXGIReportAdapterConfiguration)

extern "C" void WINAPI ExoskeletonSetBootHold(LONG hold) {
    LONG next = hold ? 1 : 0;
    LONG prev = __sync_lock_test_and_set(&g_exoBootHold, next);
    if (prev != 0 && next == 0) g_exoBootReleased = 1;
    if (g_initialized == 2 && g_targetProcess) {
        char msg[120];
        wsprintfA(msg, "ExoskeletonSetBootHold(%d -> %d) at present=%u", (int)prev, (int)next, (UINT)g_exoPresentCount);
        LogRaw(msg);
    }
}

extern "C" BOOL WINAPI ExoskeletonQueryState(ExoskeletonState* outState, UINT32 cbSize) {
    if (!outState || cbSize < sizeof(ExoskeletonState)) return FALSE;
    if (g_initialized != 2) EnsureRealDxgiLoaded();
    if (g_isSinmaiExe && g_cfg.audioMode != EXO_AUDIO_OFF) ExoAudioEnsureReady(0);
    memset(outState, 0, sizeof(ExoskeletonState));
    outState->abi_version = 1;
    UINT32 f = 0;
    if (g_targetProcess) {
        f |= EXO_FLAG_ACTIVE;
        if (g_cfg.enableFlip && g_exoVideoActive) f |= EXO_FLAG_VIDEO_PACED;
        if (g_exoSingularityActive)               f |= EXO_FLAG_SINGULARITY;
        if (g_exoAudioArmed)                      f |= EXO_FLAG_AUDIO_ARMED;
        if (g_exoAudioExclLocked)                 f |= EXO_FLAG_AUDIO_EXCL_LOCKED;
        if (g_rtBoostApplied)                     f |= EXO_FLAG_RT_BOOST;
        if (g_exoTearingActive)                   f |= EXO_FLAG_TEARING_ACTIVE;
    }
    outState->flags               = f;
    outState->pacer_mode          = (UINT32)g_cfg.pacer;
    outState->present_count       = g_exoPresentCount;
    outState->last_jit_us         = g_exoLastJitUs;
    outState->audio_buffer_frames = g_exoAudioBufFrames;
    outState->audio_sample_rate   = g_exoAudioSampleRate;
    outState->audio_bits          = g_exoAudioBits;
    outState->audio_channels      = g_exoAudioChannels;
    outState->last_audio_us       = g_exoAudioLastUs;
    return TRUE;
}

extern "C" BOOL WINAPI DllMain(HMODULE hinst, DWORD reason, void* reserved) {
    if (reason == 1) {
        g_hSelf = hinst;
        InitializeCriticalSection(&g_cs);
    } else if (reason == 0) {
        // NEVER call user32!ChangeDisplaySettingsExW inside DllMain (OS Loader Lock deadlock risk!).
        // Normal exit restores via WM_CLOSE/WM_DESTROY/TeardownSingularityPortal; hard kills restore via singularity_watchdog.exe!
        if (!reserved) {
            if (g_hLog != (HANDLE)(intptr_t)-1) { FlushFileBuffers(g_hLog); CloseHandle(g_hLog); g_hLog = (HANDLE)(intptr_t)-1; }
            DeleteCriticalSection(&g_cs);
        }
    }
    return TRUE;
}

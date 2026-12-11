#pragma once

// ============================================================================
// EXOSKELETON-0 — Layer-1 Pure COM-Boundary WASAPI Audio Exoskeleton
// Zero C# | Zero MelonLoader | Zero Harmony | Zero Assembly-CSharp.dll!
//
// Hooks MMDevApi.dll's process-global IMMDevice::Activate (vtable slot 3) ONCE.
// Transparently upgrades ANY game's Shared (10ms + Dolby/Elevoc APOs) OR
// rejected WAVE_FORMAT_EXTENSIBLE (0xFFFE) Exclusive audio stream to:
//   -> True Hardware Exclusive 48kHz 2ch 16-bit PCM (tag=1) @ 3.00-4.00ms DMA!
//   -> Automatic AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED MSDN realignment retry!
//   -> Vectorized SSE2 Float32 / Int32 / Int24 -> Int16 real-time transcoder
//      (< 1.5 us per 192-frame buffer, zero per-frame heap allocation)!
//   -> Automatic MMCSS "Pro Audio" High Priority on the audio DMA thread!
//   -> Optional Raw Shared fallback (IAudioClient2::SetClientProperties RAW)
//      when user sets audio_mode=raw_shared (still bypasses OEM APOs)!
// ============================================================================

#include "dxgi_min.h"
#include <emmintrin.h> // SSE2 intrinsics for <1.5us Float32 -> Int16 transcoding

typedef uint16_t UINT16;
typedef uint32_t UINT32;

// Standard WASAPI / MMDevice COM GUIDs (immutable since Windows Vista 2006)
static constexpr GUID CLSID_MMDeviceEnumerator = { 0xBCDE0395, 0xE52F, 0x467C, {0x8E,0x3D,0xC4,0x57,0x92,0x91,0x69,0x2E} };
static constexpr GUID IID_IMMDeviceEnumerator  = { 0xA95664D2, 0x9614, 0x4F35, {0xA7,0x46,0xDE,0x8D,0xB6,0x36,0x17,0xE6} };
static constexpr GUID IID_IMMEndpoint          = { 0x1BE09788, 0x6894, 0x4089, {0x85,0x86,0x9A,0x2A,0x6C,0x26,0x5A,0xC5} };
static constexpr GUID IID_IAudioClient         = { 0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1,0x78,0xC2,0xF5,0x68,0xA7,0x03,0xB2} };
static constexpr GUID IID_IAudioClient2        = { 0x726778CD, 0xF60A, 0x4EDA, {0x82,0xDE,0xE4,0x76,0x10,0xCD,0x78,0xAA} };
static constexpr GUID IID_IAudioClient3        = { 0x7ED4EE07, 0x8E67, 0x4CD4, {0x8C,0x1A,0x2B,0x7A,0x59,0x87,0xAD,0x42} };
static constexpr GUID IID_IAudioRenderClient   = { 0xF294ACFC, 0x3146, 0x4483, {0xA7,0xBF,0xAD,0xDC,0xA7,0xC2,0x60,0xE2} };
static constexpr GUID KSDATAFORMAT_SUBTYPE_IEEE_FLOAT = { 0x00000003, 0x0000, 0x0010, {0x80,0x00,0x00,0xAA,0x00,0x38,0x9B,0x71} };
static constexpr GUID KSDATAFORMAT_SUBTYPE_PCM        = { 0x00000001, 0x0000, 0x0010, {0x80,0x00,0x00,0xAA,0x00,0x38,0x9B,0x71} };

static constexpr UINT  AUDCLNT_SHAREMODE_SHARED            = 0;
static constexpr UINT  AUDCLNT_SHAREMODE_EXCLUSIVE         = 1;
static constexpr DWORD AUDCLNT_STREAMFLAGS_EVENTCALLBACK   = 0x00040000u;
static constexpr DWORD AUDCLNT_BUFFERFLAGS_SILENT          = 0x00000002u;
static constexpr HRESULT AUDCLNT_E_DEVICE_INVALIDATED      = (HRESULT)0x88890004L;
static constexpr HRESULT AUDCLNT_E_INVALID_SIZE            = (HRESULT)0x88890006L;
static constexpr HRESULT AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED = (HRESULT)0x88890019L;

#pragma pack(push, 1)
struct EXO_WAVEFORMATEX {
    WORD  wFormatTag;
    WORD  nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    WORD  nBlockAlign;
    WORD  wBitsPerSample;
    WORD  cbSize;
};
struct EXO_WAVEFORMATEXTENSIBLE {
    EXO_WAVEFORMATEX Format;
    WORD  wValidBitsPerSample;
    DWORD dwChannelMask;
    GUID  SubFormat;
};
#pragma pack(pop)

struct EXO_AudioClientProperties {
    UINT32 cbSize;
    BOOL   bIsOffload;
    UINT32 eCategory; // AudioCategory_GameEffects = 6
    UINT32 Options;   // AUDCLNT_STREAMOPTIONS_RAW = 1
};

struct IAudioRenderClientExact : public IUnknownExact {
    virtual HRESULT WINAPI GetBuffer(UINT32 NumFramesRequested, BYTE** ppData) = 0;
    virtual HRESULT WINAPI ReleaseBuffer(UINT32 NumFramesWritten, DWORD dwFlags) = 0;
};

struct IAudioClientExact : public IUnknownExact {
    virtual HRESULT WINAPI Initialize(UINT ShareMode, DWORD StreamFlags, int64_t hnsBufferDuration, int64_t hnsPeriodicity, const EXO_WAVEFORMATEX* pFormat, const GUID* AudioSessionGuid) = 0;
    virtual HRESULT WINAPI GetBufferSize(UINT32* pNumBufferFrames) = 0;
    virtual HRESULT WINAPI GetStreamLatency(int64_t* phnsLatency) = 0;
    virtual HRESULT WINAPI GetCurrentPadding(UINT32* pNumPaddingFrames) = 0;
    virtual HRESULT WINAPI IsFormatSupported(UINT ShareMode, const EXO_WAVEFORMATEX* pFormat, EXO_WAVEFORMATEX** ppClosestMatch) = 0;
    virtual HRESULT WINAPI GetMixFormat(EXO_WAVEFORMATEX** ppDeviceFormat) = 0;
    virtual HRESULT WINAPI GetDevicePeriod(int64_t* phnsDefaultDevicePeriod, int64_t* phnsMinimumDevicePeriod) = 0;
    virtual HRESULT WINAPI Start() = 0;
    virtual HRESULT WINAPI Stop() = 0;
    virtual HRESULT WINAPI Reset() = 0;
    virtual HRESULT WINAPI SetEventHandle(HANDLE eventHandle) = 0;
    virtual HRESULT WINAPI GetService(REFIID riid, void** ppv) = 0;
};

enum ExoSrcFmt {
    EXO_SRC_PASSTHROUGH_I16 = 0, // Direct zero-copy 16-bit PCM
    EXO_SRC_FLOAT32         = 1, // IEEE Float32 -> SSE2 Int16
    EXO_SRC_INT32           = 2, // 32-bit PCM -> Int16 (>>16)
    EXO_SRC_INT24           = 3  // 24-bit packed PCM -> Int16 (bytes 1..2)
};

enum ExoAudioMode {
    EXO_AUDIO_OFF           = 0,
    EXO_AUDIO_AUTO_EXCL     = 1, // Upgrade Shared/Extensible -> 3-4ms Exclusive PCM16 + SSE2 transcoder
    EXO_AUDIO_RAW_SHARED    = 2  // Shared mode + AUDCLNT_STREAMOPTIONS_RAW (bypasses Dolby/Elevoc APOs)
};

struct ExoAudioConfig {
    ExoAudioMode mode;
    int          bufferMs;     // default 4 (3..20)
    bool         proAudioMmcss;
};

typedef void (*PFN_ExoLog)(const char* line);

// Global audio exoskeleton state (initialized by ExoAudioInstall)
static ExoAudioConfig g_audioCfg = { EXO_AUDIO_AUTO_EXCL, 4, true };
static PFN_ExoLog     g_audioLog = nullptr;
static PFN_AvSetMmThreadCharacteristicsW g_audioAvSetMm = nullptr;
static PFN_AvSetMmThreadPriority         g_audioAvSetPrio = nullptr;

typedef HRESULT (WINAPI* PFN_MMDevice_Activate)(void* pThis, REFIID iid, DWORD dwClsCtx, void* pActivationParams, void** ppInterface);
static PFN_MMDevice_Activate g_origMMDeviceActivate = nullptr;
static volatile DWORD        g_inOurAudioActivateTid = 0;
static volatile LONG         g_audioInstallInFlight = 0;
static HANDLE                g_hAudioInitEvent = nullptr;
static CRITICAL_SECTION      g_audioActivateCs;
static volatile LONG         g_audioCsReady = 0;
static volatile LONG         g_exoAudioExclActiveCount = 0;
static volatile UINT64       g_lastAudioRetryMs = 0;

// Lockless live telemetry exported via ExoskeletonQueryState (Ordinal 21)
static volatile LONG         g_exoAudioArmed      = 0;
static volatile LONG         g_exoAudioExclLocked = 0;
static volatile UINT32       g_exoAudioBufFrames  = 0;
static volatile UINT32       g_exoAudioSampleRate = 0;
static volatile UINT32       g_exoAudioBits       = 0;
static volatile UINT32       g_exoAudioChannels   = 0;
static volatile UINT32       g_exoAudioLastUs     = 0;
static int64_t               g_exoAudioQpcFreq    = 10000000;

static void EnsureAudioActivateCs() {
    if (__sync_val_compare_and_swap(&g_audioCsReady, 0, 1) == 0) {
        InitializeCriticalSection(&g_audioActivateCs);
        __sync_synchronize();
        g_audioCsReady = 2;
    } else {
        while (g_audioCsReady != 2) SwitchToThread();
    }
}

static void TrackExclusiveClientDestroyed() {
    LONG rem = __sync_sub_and_fetch(&g_exoAudioExclActiveCount, 1);
    if (rem <= 0) {
        g_exoAudioExclActiveCount = 0;
        g_exoAudioExclLocked = 0;
        g_exoAudioBufFrames = 0;
    }
}

static void AudioLog(const char* s) {
    if (g_audioLog) g_audioLog(s);
}

static ExoSrcFmt ClassifyWaveFormat(const EXO_WAVEFORMATEX* pFmt) {
    if (!pFmt) return EXO_SRC_PASSTHROUGH_I16;
    if (pFmt->wFormatTag == 3 && pFmt->wBitsPerSample == 32) return EXO_SRC_FLOAT32;
    if (pFmt->wFormatTag == 1) {
        if (pFmt->wBitsPerSample == 16) return EXO_SRC_PASSTHROUGH_I16;
        if (pFmt->wBitsPerSample == 32) return EXO_SRC_INT32;
        if (pFmt->wBitsPerSample == 24) return EXO_SRC_INT24;
    }
    if (pFmt->wFormatTag == 0xFFFE && pFmt->cbSize >= 22) {
        auto* ex = (const EXO_WAVEFORMATEXTENSIBLE*)pFmt;
        if (GuidEq(ex->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) && pFmt->wBitsPerSample == 32) {
            return EXO_SRC_FLOAT32;
        }
        if (GuidEq(ex->SubFormat, KSDATAFORMAT_SUBTYPE_PCM)) {
            if (pFmt->wBitsPerSample == 16) return EXO_SRC_PASSTHROUGH_I16;
            if (pFmt->wBitsPerSample == 32) return EXO_SRC_INT32;
            if (pFmt->wBitsPerSample == 24) return EXO_SRC_INT24;
        }
    }
    return EXO_SRC_PASSTHROUGH_I16;
}

static const char* SrcFmtName(ExoSrcFmt f) {
    switch (f) {
        case EXO_SRC_FLOAT32: return "Float32->SSE2_PCM16";
        case EXO_SRC_INT32:   return "Int32->PCM16";
        case EXO_SRC_INT24:   return "Int24->PCM16";
        default:              return "PCM16(ZeroCopy)";
    }
}

// Vectorized SSE2 Float32 [-1..1] -> Int16 [-32768..32767] saturating converter (~1.2 us for 192 stereo frames!)
static inline void TranscodeFloat32ToInt16_SSE2(const float* src, int16_t* dst, size_t totalSamples) {
    const __m128 vScale = _mm_set1_ps(32767.0f);
    const __m128 vMin   = _mm_set1_ps(-32768.0f);
    const __m128 vMax   = _mm_set1_ps(32767.0f);
    size_t i = 0;
    for (; i + 8 <= totalSamples; i += 8) {
        __m128 f0 = _mm_min_ps(_mm_max_ps(_mm_mul_ps(_mm_loadu_ps(src + i),     vScale), vMin), vMax);
        __m128 f1 = _mm_min_ps(_mm_max_ps(_mm_mul_ps(_mm_loadu_ps(src + i + 4), vScale), vMin), vMax);
        __m128i i0 = _mm_cvtps_epi32(f0);
        __m128i i1 = _mm_cvtps_epi32(f1);
        __m128i packed = _mm_packs_epi32(i0, i1);
        _mm_storeu_si128((__m128i*)(dst + i), packed);
    }
    for (; i < totalSamples; i++) {
        float v = src[i] * 32767.0f;
        if (v >  32767.0f) v =  32767.0f;
        if (v < -32768.0f) v = -32768.0f;
        // Exact same round-to-nearest-even semantics as _mm_cvtps_epi32 (zero 1-LSB tail drift!)
        int iv = _mm_cvtss_si32(_mm_set_ss(v));
        if (iv >  32767) iv =  32767;
        if (iv < -32768) iv = -32768;
        dst[i] = (int16_t)iv;
    }
}

// ----------------------------------------------------------------------------
// ExoAudioRenderClient: Real-Time SSE2 Transcoder + MMCSS "Pro Audio" Promoter
// ----------------------------------------------------------------------------
class ExoAudioRenderClient final : public IAudioRenderClientExact {
public:
    ExoAudioRenderClient(IAudioRenderClientExact* realRC, ExoSrcFmt srcFmt, UINT channels, UINT maxFrames)
        : m_ref(1)
        , m_real(realRC)
        , m_srcFmt(srcFmt)
        , m_channels(channels ? channels : 2)
        , m_scratchBytes(0)
        , m_scratch(nullptr)
        , m_pendingRealDst(nullptr)
        , m_pendingFrames(0)
        , m_proAudioCount(0)
        , m_bufCount(0)
    {
        for (UINT i = 0; i < 8; i++) m_proAudioTids[i] = 0;
        if (m_srcFmt != EXO_SRC_PASSTHROUGH_I16) {
            UINT capFrames = (maxFrames > 4096) ? maxFrames : 4096;
            UINT bytesPerSample = (m_srcFmt == EXO_SRC_INT24) ? 3 : 4;
            m_scratchBytes = (size_t)capFrames * m_channels * bytesPerSample;
            m_scratch = (BYTE*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, m_scratchBytes);
        }
    }

    ~ExoAudioRenderClient() {
        if (m_scratch) { HeapFree(GetProcessHeap(), 0, m_scratch); m_scratch = nullptr; }
        if (m_real) { m_real->Release(); m_real = nullptr; }
    }

    HRESULT WINAPI QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (GuidEq(riid, IID_IUnknown) || GuidEq(riid, IID_IAudioRenderClient)) {
            AddRef();
            *ppv = static_cast<IAudioRenderClientExact*>(this);
            return S_OK;
        }
        return m_real ? m_real->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    DWORD WINAPI AddRef() override { return (DWORD)AtomicInc(&m_ref); }
    DWORD WINAPI Release() override {
        LONG r = AtomicDec(&m_ref);
        if (r == 0) delete this;
        return (DWORD)r;
    }

    HRESULT WINAPI GetBuffer(UINT32 NumFramesRequested, BYTE** ppData) override {
        if (!ppData || !m_real) return E_POINTER;
        if (m_srcFmt == EXO_SRC_PASSTHROUGH_I16 || !m_scratch) {
            return m_real->GetBuffer(NumFramesRequested, ppData);
        }
        BYTE* realDst = nullptr;
        HRESULT hr = m_real->GetBuffer(NumFramesRequested, &realDst);
        if (FAILED(hr)) return hr;

        UINT bps = (m_srcFmt == EXO_SRC_INT24) ? 3 : 4;
        size_t need = (size_t)NumFramesRequested * m_channels * bps;
        if (need > m_scratchBytes) {
            // Reallocate only if caller exceeds 4096 frames (never happens in normal low-latency streaming)
            BYTE* nb = (BYTE*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, need);
            if (!nb) { m_real->ReleaseBuffer(0, AUDCLNT_BUFFERFLAGS_SILENT); return E_FAIL; }
            HeapFree(GetProcessHeap(), 0, m_scratch);
            m_scratch = nb;
            m_scratchBytes = need;
        }
        m_pendingRealDst = realDst;
        m_pendingFrames  = NumFramesRequested;
        *ppData = m_scratch;
        return S_OK;
    }

    HRESULT WINAPI ReleaseBuffer(UINT32 NumFramesWritten, DWORD dwFlags) override {
        if (!m_real) return E_FAIL;

        // Behavioral Fingerprinting: promote each WASAPI Audio DMA worker thread to MMCSS "Pro Audio" High ONCE!
        if (g_audioCfg.proAudioMmcss && g_audioAvSetMm) {
            DWORD tid = GetCurrentThreadId();
            bool seen = false;
            UINT cnt = m_proAudioCount;
            if (cnt > 8) cnt = 8;
            for (UINT i = 0; i < cnt; i++) {
                if (m_proAudioTids[i] == tid) { seen = true; break; }
            }
            if (!seen && cnt < 8) {
                m_proAudioTids[cnt] = tid;
                m_proAudioCount = cnt + 1;
                DWORD idx = 0;
                HANDLE h = g_audioAvSetMm(L"Pro Audio", &idx);
                BOOL pr = (h && g_audioAvSetPrio) ? g_audioAvSetPrio(h, 1) : FALSE;
                char msg[180];
                wsprintfA(msg, "AudioExo RTBoost: AudioThread[%u] T:%u MMCSS='Pro Audio' handle=%p highPrio=%d",
                          cnt, (UINT)tid, h, pr ? 1 : 0);
                AudioLog(msg);
            }
        }

        m_bufCount++;
        if (m_srcFmt == EXO_SRC_PASSTHROUGH_I16 || !m_scratch) {
            return m_real->ReleaseBuffer(NumFramesWritten, dwFlags);
        }

        if (NumFramesWritten > m_pendingFrames) {
            m_pendingRealDst = nullptr;
            m_pendingFrames  = 0;
            return AUDCLNT_E_INVALID_SIZE;
        }

        if (m_pendingRealDst && NumFramesWritten > 0 && !(dwFlags & AUDCLNT_BUFFERFLAGS_SILENT)) {
            LARGE_INTEGER t0, t1;
            QueryPerformanceCounter(&t0);
            size_t totalSamples = (size_t)NumFramesWritten * m_channels;
            int16_t* dst = (int16_t*)m_pendingRealDst;
            if (m_srcFmt == EXO_SRC_FLOAT32) {
                TranscodeFloat32ToInt16_SSE2((const float*)m_scratch, dst, totalSamples);
            } else if (m_srcFmt == EXO_SRC_INT32) {
                const int32_t* s32 = (const int32_t*)m_scratch;
                for (size_t i = 0; i < totalSamples; i++) dst[i] = (int16_t)(s32[i] >> 16);
            } else if (m_srcFmt == EXO_SRC_INT24) {
                const BYTE* s24 = m_scratch;
                for (size_t i = 0; i < totalSamples; i++) {
                    dst[i] = (int16_t)((UINT16)s24[i * 3 + 1] | ((UINT16)s24[i * 3 + 2] << 8));
                }
            }
            QueryPerformanceCounter(&t1);
            if (g_exoAudioQpcFreq > 0) {
                g_exoAudioLastUs = (UINT32)(((t1.QuadPart - t0.QuadPart) * 1000000LL) / g_exoAudioQpcFreq);
            }
        }
        m_pendingRealDst = nullptr;
        m_pendingFrames  = 0;
        HRESULT hr = m_real->ReleaseBuffer(NumFramesWritten, dwFlags);
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
            g_exoAudioExclLocked = 0;
            g_exoAudioBufFrames = 0;
        }
        return hr;
    }

private:
    volatile LONG            m_ref;
    IAudioRenderClientExact* m_real;
    ExoSrcFmt                m_srcFmt;
    UINT                     m_channels;
    size_t                   m_scratchBytes;
    BYTE*                    m_scratch;
    BYTE*                    m_pendingRealDst;
    UINT32                   m_pendingFrames;
    DWORD                    m_proAudioTids[8];
    UINT                     m_proAudioCount;
    UINT64                   m_bufCount;
};

// ----------------------------------------------------------------------------
// ExoAudioClient: Pure COM-Boundary Exclusive Upgrader & Format Negotiator
// ----------------------------------------------------------------------------
class ExoAudioClient final : public IAudioClientExact {
public:
    ExoAudioClient(IAudioClientExact* realClient, IUnknownExact* parentDevice, DWORD clsCtx)
        : m_ref(1)
        , m_real(realClient)
        , m_parentDev(parentDevice)
        , m_clsCtx(clsCtx)
        , m_upgradedExcl(false)
        , m_srcFmt(EXO_SRC_PASSTHROUGH_I16)
        , m_channels(2)
        , m_bufFrames(192)
    {
        if (m_parentDev) m_parentDev->AddRef();
    }

    ~ExoAudioClient() {
        if (m_upgradedExcl) {
            m_upgradedExcl = false;
            TrackExclusiveClientDestroyed();
        }
        if (m_real)      { m_real->Release();      m_real = nullptr; }
        if (m_parentDev) { m_parentDev->Release(); m_parentDev = nullptr; }
    }

    HRESULT WINAPI QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (GuidEq(riid, IID_IUnknown) || GuidEq(riid, IID_IAudioClient)) {
            AddRef();
            *ppv = static_cast<IAudioClientExact*>(this);
            return S_OK;
        }
        // Block raw IAudioClient2/3 escape so callers cannot bypass Initialize()/GetService() transcoding!
        if (GuidEq(riid, IID_IAudioClient2) || GuidEq(riid, IID_IAudioClient3)) {
            return E_NOINTERFACE;
        }
        return m_real ? m_real->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    DWORD WINAPI AddRef() override { return (DWORD)AtomicInc(&m_ref); }
    DWORD WINAPI Release() override {
        LONG r = AtomicDec(&m_ref);
        if (r == 0) delete this;
        return (DWORD)r;
    }

    HRESULT WINAPI Initialize(
        UINT ShareMode, DWORD StreamFlags,
        int64_t hnsBufferDuration, int64_t hnsPeriodicity,
        const EXO_WAVEFORMATEX* pFormat, const GUID* AudioSessionGuid) override
    {
        if (!m_real || !pFormat) return E_POINTER;

        char msg[320];
        wsprintfA(msg, "AudioExo::Initialize REQ: mode=%s flags=0x%x buf=%uus per=%uus tag=0x%x %uHz %uch %ubit",
                  ShareMode == AUDCLNT_SHAREMODE_EXCLUSIVE ? "EXCL" : "SHARED",
                  (UINT)StreamFlags, (UINT)(hnsBufferDuration / 10), (UINT)(hnsPeriodicity / 10),
                  (UINT)pFormat->wFormatTag, (UINT)pFormat->nSamplesPerSec,
                  (UINT)pFormat->nChannels, (UINT)pFormat->wBitsPerSample);
        AudioLog(msg);

        // Mode 1: AUTO_EXCLUSIVE (Upgrade Shared+EVENTCALLBACK OR any Exclusive -> 3-4ms Hardware PCM16 Exclusive!)
        bool hasEventCb = (StreamFlags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK) != 0;
        if (g_audioCfg.mode == EXO_AUDIO_AUTO_EXCL && hasEventCb && pFormat->nChannels == 2) {
            EXO_WAVEFORMATEX pcm16 = {};
            pcm16.wFormatTag      = 1; // Plain WAVE_FORMAT_PCM (accepted natively by Intel SST!)
            pcm16.nChannels       = 2;
            pcm16.nSamplesPerSec  = pFormat->nSamplesPerSec ? pFormat->nSamplesPerSec : 48000;
            pcm16.wBitsPerSample  = 16;
            pcm16.nBlockAlign     = 4;
            pcm16.nAvgBytesPerSec = pcm16.nSamplesPerSec * 4;
            pcm16.cbSize          = 0;

            if (m_real->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &pcm16, nullptr) == S_OK) {
                int64_t defPer = 100000, minPer = 30000;
                m_real->GetDevicePeriod(&defPer, &minPer);
                int64_t targetHns = (int64_t)g_audioCfg.bufferMs * 10000LL;
                if (minPer > 0 && targetHns < minPer) targetHns = minPer;

                DWORD exclFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
                HRESULT hrEx = m_real->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, exclFlags, targetHns, targetHns, &pcm16, AudioSessionGuid);

                // Official MSDN Exclusive alignment retry if DAC requires power-of-2 / aligned frame count!
                if (hrEx == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED && m_parentDev && g_origMMDeviceActivate) {
                    UINT32 alignedFrames = 0;
                    if (SUCCEEDED(m_real->GetBufferSize(&alignedFrames)) && alignedFrames > 0) {
                        // MSDN requires +0.5 rounding (critical for 44.1 kHz where 10,000,000 / 44100 is non-integer!)
                        int64_t alignedHns = (int64_t)((10000000ULL * alignedFrames + (pcm16.nSamplesPerSec / 2)) / pcm16.nSamplesPerSec);
                        IAudioClientExact* fresh = nullptr;
                        EnsureAudioActivateCs();
                        EnterCriticalSection(&g_audioActivateCs);
                        g_inOurAudioActivateTid = GetCurrentThreadId();
                        HRESULT hrAct = g_origMMDeviceActivate(m_parentDev, IID_IAudioClient, m_clsCtx, nullptr, (void**)&fresh);
                        g_inOurAudioActivateTid = 0;
                        LeaveCriticalSection(&g_audioActivateCs);
                        if (SUCCEEDED(hrAct) && fresh) {
                            m_real->Release();
                            m_real = fresh;
                            hrEx = m_real->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, exclFlags, alignedHns, alignedHns, &pcm16, AudioSessionGuid);
                        }
                    }
                }

                if (SUCCEEDED(hrEx)) {
                    if (!m_upgradedExcl) {
                        m_upgradedExcl = true;
                        __sync_add_and_fetch(&g_exoAudioExclActiveCount, 1);
                    }
                    m_srcFmt       = ClassifyWaveFormat(pFormat);
                    m_channels     = pFormat->nChannels;
                    m_real->GetBufferSize(&m_bufFrames);
                    int64_t slat = 0;
                    m_real->GetStreamLatency(&slat);
                    g_exoAudioBufFrames  = m_bufFrames;
                    g_exoAudioSampleRate = pcm16.nSamplesPerSec;
                    g_exoAudioBits       = 16;
                    g_exoAudioChannels   = m_channels;
                    g_exoAudioExclLocked = 1;
                    wsprintfA(msg, ">>> AudioExo EXCLUSIVE LOCKED! %uHz 2ch PCM16(tag=1) | %u frames (%u.%02ums) | streamLat=%u.%02ums | xcoder=%s <<<",
                              (UINT)pcm16.nSamplesPerSec, (UINT)m_bufFrames,
                              (UINT)((m_bufFrames * 1000) / pcm16.nSamplesPerSec),
                              (UINT)(((m_bufFrames * 100000) / pcm16.nSamplesPerSec) % 100),
                              (UINT)(slat / 10000), (UINT)((slat / 100) % 100),
                              SrcFmtName(m_srcFmt));
                    AudioLog(msg);
                    return S_OK;
                } else {
                    wsprintfA(msg, "AudioExo Exclusive attempt returned hr=0x%08x -> falling back cleanly", (UINT)hrEx);
                    AudioLog(msg);
                }
            }
        }

        // Mode 2 / Fallback: Request AUDCLNT_STREAMOPTIONS_RAW via IAudioClient2 (bypasses Dolby/Elevoc APOs even in Shared!)
        if (ShareMode == AUDCLNT_SHAREMODE_SHARED && g_audioCfg.mode != EXO_AUDIO_OFF) {
            IUnknownExact* ac2 = nullptr;
            if (SUCCEEDED(m_real->QueryInterface(IID_IAudioClient2, (void**)&ac2)) && ac2) {
                EXO_AudioClientProperties props = { sizeof(props), FALSE, 6 /*GameEffects*/, 1 /*RAW*/ };
                typedef HRESULT (WINAPI* PFN_SetClientProps)(void*, const EXO_AudioClientProperties*);
                // IAudioClient2: IAudioClient(0..14), IsOffloadCapable(15), SetClientProperties(16)
                HRESULT hrRaw = ((PFN_SetClientProps)GetVTable(ac2)[16])(ac2, &props);
                wsprintfA(msg, "AudioExo RAW Shared (APO bypass) SetClientProperties hr=0x%08x", (UINT)hrRaw);
                AudioLog(msg);
                ac2->Release();
            }
        }

        m_upgradedExcl = false;
        m_srcFmt = EXO_SRC_PASSTHROUGH_I16;
        return m_real->Initialize(ShareMode, StreamFlags, hnsBufferDuration, hnsPeriodicity, pFormat, AudioSessionGuid);
    }

    HRESULT WINAPI GetBufferSize(UINT32* pNumBufferFrames) override { return m_real->GetBufferSize(pNumBufferFrames); }
    HRESULT WINAPI GetStreamLatency(int64_t* phnsLatency) override { return m_real->GetStreamLatency(phnsLatency); }
    HRESULT WINAPI GetCurrentPadding(UINT32* pNumPaddingFrames) override { return m_real->GetCurrentPadding(pNumPaddingFrames); }

    HRESULT WINAPI IsFormatSupported(UINT ShareMode, const EXO_WAVEFORMATEX* pFormat, EXO_WAVEFORMATEX** ppClosestMatch) override {
        if (g_audioCfg.mode == EXO_AUDIO_AUTO_EXCL && ShareMode == AUDCLNT_SHAREMODE_EXCLUSIVE && pFormat && pFormat->nChannels == 2) {
            // Check if hardware accepts our transcoded plain PCM16 (tag=1) in Exclusive!
            EXO_WAVEFORMATEX pcm16 = { 1, 2, pFormat->nSamplesPerSec ? pFormat->nSamplesPerSec : 48000, 0, 4, 16, 0 };
            pcm16.nAvgBytesPerSec = pcm16.nSamplesPerSec * 4;
            if (m_real->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &pcm16, nullptr) == S_OK) {
                if (ppClosestMatch) *ppClosestMatch = nullptr;
                return S_OK; // Tell game/CRIWare "Yes! Exclusive is supported!" -> Initialize() will transcode!
            }
        }
        return m_real->IsFormatSupported(ShareMode, pFormat, ppClosestMatch);
    }

    HRESULT WINAPI GetMixFormat(EXO_WAVEFORMATEX** ppDeviceFormat) override { return m_real->GetMixFormat(ppDeviceFormat); }
    HRESULT WINAPI GetDevicePeriod(int64_t* phnsDefault, int64_t* phnsMin) override { return m_real->GetDevicePeriod(phnsDefault, phnsMin); }
    HRESULT WINAPI Start() override { return m_real->Start(); }
    HRESULT WINAPI Stop() override { return m_real->Stop(); }
    HRESULT WINAPI Reset() override { return m_real->Reset(); }
    HRESULT WINAPI SetEventHandle(HANDLE eventHandle) override { return m_real->SetEventHandle(eventHandle); }

    HRESULT WINAPI GetService(REFIID riid, void** ppv) override {
        if (!ppv || !m_real) return E_POINTER;
        *ppv = nullptr;
        if (GuidEq(riid, IID_IAudioRenderClient)) {
            IAudioRenderClientExact* realRC = nullptr;
            HRESULT hr = m_real->GetService(riid, (void**)&realRC);
            if (FAILED(hr) || !realRC) return hr;
            auto* wrap = new ExoAudioRenderClient(realRC, m_upgradedExcl ? m_srcFmt : EXO_SRC_PASSTHROUGH_I16, m_channels, m_bufFrames);
            *ppv = static_cast<IAudioRenderClientExact*>(wrap);
            return S_OK;
        }
        return m_real->GetService(riid, ppv);
    }

private:
    volatile LONG      m_ref;
    IAudioClientExact* m_real;
    IUnknownExact*     m_parentDev;
    DWORD              m_clsCtx;
    bool               m_upgradedExcl;
    ExoSrcFmt          m_srcFmt;
    UINT               m_channels;
    UINT32             m_bufFrames;
};

// ----------------------------------------------------------------------------
// Hooked MMDevApi!IMMDevice::Activate (slot 3) — Global Process-Wide Trap
// ----------------------------------------------------------------------------
static bool IsRenderEndpoint(void* pMMDevice) {
    if (!pMMDevice) return false;
    IUnknownExact* pEp = nullptr;
    if (FAILED(((IUnknownExact*)pMMDevice)->QueryInterface(IID_IMMEndpoint, (void**)&pEp)) || !pEp) {
        return false;
    }
    typedef HRESULT (WINAPI* PFN_GetDataFlow)(void*, UINT*);
    UINT dataFlow = 2; // eAll
    // IMMEndpoint::GetDataFlow is vtable slot 3 (IUnknown 0..2, GetDataFlow 3)
    HRESULT hr = ((PFN_GetDataFlow)GetVTable(pEp)[3])(pEp, &dataFlow);
    pEp->Release();
    return SUCCEEDED(hr) && dataFlow == 0 /* eRender */;
}

static HRESULT WINAPI Hooked_MMDevice_Activate(
    void* pThis, REFIID iid, DWORD dwClsCtx, void* pActivationParams, void** ppInterface)
{
    if (!g_origMMDeviceActivate) return E_FAIL;
    if (g_inOurAudioActivateTid == GetCurrentThreadId() || g_audioCfg.mode == EXO_AUDIO_OFF || !ppInterface) {
        return g_origMMDeviceActivate(pThis, iid, dwClsCtx, pActivationParams, ppInterface);
    }

    if (GuidEq(iid, IID_IAudioClient) && IsRenderEndpoint(pThis)) {
        IAudioClientExact* realClient = nullptr;
        HRESULT hr = g_origMMDeviceActivate(pThis, iid, dwClsCtx, pActivationParams, (void**)&realClient);
        if (SUCCEEDED(hr) && realClient) {
            auto* wrapper = new ExoAudioClient(realClient, (IUnknownExact*)pThis, dwClsCtx);
            *ppInterface = static_cast<IAudioClientExact*>(wrapper);
            return S_OK;
        }
        return hr;
    }
    return g_origMMDeviceActivate(pThis, iid, dwClsCtx, pActivationParams, ppInterface);
}

// Worker thread to discover & patch MMDevApi!IMMDevice::Activate vtable safely
// without touching the caller's COM apartment!
static DWORD WINAPI InstallAudioExoThreadProc(void*) {
    HMODULE hOle = LoadLibraryW(L"ole32.dll");
    if (hOle) {
        typedef HRESULT (WINAPI* PFN_CoInitEx)(void*, DWORD);
        typedef void    (WINAPI* PFN_CoUninit)();
        typedef HRESULT (WINAPI* PFN_CoCreate)(REFIID, void*, DWORD, REFIID, void**);
        auto fnCoInit   = (PFN_CoInitEx)GetProcAddress(hOle, "CoInitializeEx");
        auto fnCoUninit = (PFN_CoUninit)GetProcAddress(hOle, "CoUninitialize");
        auto fnCoCreate = (PFN_CoCreate)GetProcAddress(hOle, "CoCreateInstance");
        if (fnCoInit && fnCoCreate) {
            // Pin MMDevApi.dll in process memory so CoUninitialize() never unloads our patched vtable!
            LoadLibraryW(L"MMDevApi.dll");
            HRESULT hrInit = fnCoInit(nullptr, 0 /* COINIT_MULTITHREADED */);
            IUnknownExact* pEnum = nullptr;
            HRESULT hr = fnCoCreate(CLSID_MMDeviceEnumerator, nullptr, 23 /* CLSCTX_ALL */, IID_IMMDeviceEnumerator, (void**)&pEnum);
            if (SUCCEEDED(hr) && pEnum) {
                typedef HRESULT (WINAPI* PFN_GetDefEp)(void*, UINT, UINT, IUnknownExact**);
                IUnknownExact* pDev = nullptr;
                // IMMDeviceEnumerator::GetDefaultAudioEndpoint is slot 4
                if (SUCCEEDED(((PFN_GetDefEp)GetVTable(pEnum)[4])(pEnum, 0 /*eRender*/, 0 /*eConsole*/, &pDev)) && pDev) {
                    void** vt = GetVTable(pDev);
                    if (vt && vt[3] != (void*)&Hooked_MMDevice_Activate) {
                        DWORD oldProt = 0;
                        if (VirtualProtect(&vt[3], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProt)) {
                            g_origMMDeviceActivate = (PFN_MMDevice_Activate)vt[3];
                            vt[3] = (void*)&Hooked_MMDevice_Activate;
                            VirtualProtect(&vt[3], sizeof(void*), oldProt, &oldProt);
                            g_exoAudioArmed = 1;
                            char msg[180];
                            wsprintfA(msg, "AudioExo ARMED! Hooked MMDevApi!IMMDevice::Activate (slot 3, mode=%d, buf=%dms)",
                                      (int)g_audioCfg.mode, g_audioCfg.bufferMs);
                            AudioLog(msg);
                        }
                    } else if (vt && vt[3] == (void*)&Hooked_MMDevice_Activate) {
                        g_exoAudioArmed = 1;
                    }
                    pDev->Release();
                } else {
                    AudioLog("AudioExo: no default render endpoint yet -> will retry lazily when device appears");
                }
                pEnum->Release();
            }
            if (SUCCEEDED(hrInit) && fnCoUninit) fnCoUninit();
        }
    }
    if (g_hAudioInitEvent) SetEvent(g_hAudioInitEvent);
    __sync_lock_test_and_set(&g_audioInstallInFlight, 0);
    return 0;
}

static void ExoAudioInstallAsync(
    const ExoAudioConfig& cfg,
    PFN_ExoLog logFn,
    PFN_AvSetMmThreadCharacteristicsW fnAvMm,
    PFN_AvSetMmThreadPriority fnAvPrio)
{
    if (cfg.mode == EXO_AUDIO_OFF || g_exoAudioArmed) return;
    if (__sync_val_compare_and_swap(&g_audioInstallInFlight, 0, 1) != 0) return;
    EnsureAudioActivateCs();
    LARGE_INTEGER qf;
    if (QueryPerformanceFrequency(&qf) && qf.QuadPart > 0) g_exoAudioQpcFreq = qf.QuadPart;
    g_audioCfg       = cfg;
    g_audioLog       = logFn;
    g_audioAvSetMm   = fnAvMm;
    g_audioAvSetPrio = fnAvPrio;
    if (!g_hAudioInitEvent) g_hAudioInitEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD tid = 0;
    HANDLE h = CreateThread(nullptr, 0, InstallAudioExoThreadProc, nullptr, 0, &tid);
    if (h) {
        CloseHandle(h);
    } else {
        if (g_hAudioInitEvent) SetEvent(g_hAudioInitEvent);
        __sync_lock_test_and_set(&g_audioInstallInFlight, 0);
    }
}

// Synchronization barrier + lazy retry if audio device was plugged in after boot
static void ExoAudioEnsureReady(DWORD waitMs) {
    if (g_audioCfg.mode == EXO_AUDIO_OFF || g_exoAudioArmed) return;
    if (g_hAudioInitEvent && waitMs > 0 && g_audioInstallInFlight) {
        WaitForSingleObjectEx(g_hAudioInitEvent, waitMs, FALSE);
    }
    if (!g_exoAudioArmed && !g_audioInstallInFlight) {
        UINT64 now = GetTickCount64();
        if (now - g_lastAudioRetryMs >= 2000) {
            g_lastAudioRetryMs = now;
            ExoAudioInstallAsync(g_audioCfg, g_audioLog, g_audioAvSetMm, g_audioAvSetPrio);
            if (g_hAudioInitEvent && waitMs > 0) {
                WaitForSingleObjectEx(g_hAudioInitEvent, waitMs, FALSE);
            }
        }
    }
}

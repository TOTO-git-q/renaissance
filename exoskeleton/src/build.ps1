$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path

# Locate LLVM toolchain (zero Windows SDK / zero CRT required)
$llvmCandidates = @(
    $env:LLVM_BIN,
    'C:\Program Files\LLVM\bin',
    'C:\LLVM\bin'
) | Where-Object { $_ -and (Test-Path (Join-Path $_ 'clang++.exe')) }
$llvmCandidates = @($llvmCandidates)
if ($llvmCandidates.Count -eq 0) { throw 'LLVM toolchain (clang++.exe, llvm-dlltool.exe, lld-link.exe) not found. Set LLVM_BIN or install LLVM.' }
$llvm    = $llvmCandidates[0]
$clang   = Join-Path $llvm 'clang++.exe'
$dlltool = Join-Path $llvm 'llvm-dlltool.exe'
$lld     = Join-Path $llvm 'lld-link.exe'
$readobj = Join-Path $llvm 'llvm-readobj.exe'

$build = Join-Path $root 'build'
New-Item -ItemType Directory -Force -Path $build | Out-Null

# Minimal zero-SDK import libraries for kernel32.dll and user32.dll
@'
LIBRARY kernel32.dll
EXPORTS
    LoadLibraryW
    GetProcAddress
    GetSystemDirectoryW
    GetModuleFileNameW
    VirtualProtect
    InitializeCriticalSection
    EnterCriticalSection
    LeaveCriticalSection
    DeleteCriticalSection
    CreateFileW
    WriteFile
    FlushFileBuffers
    CloseHandle
    WaitForSingleObjectEx
    CreateThread
    CreateProcessW
    QueryPerformanceCounter
    QueryPerformanceFrequency
    GetProcessHeap
    HeapAlloc
    HeapFree
    GetPrivateProfileIntW
    GetPrivateProfileStringW
    InterlockedIncrement
    InterlockedDecrement
    InterlockedCompareExchangePointer
    GetCurrentProcessId
    GetCurrentThreadId
    GetCurrentProcess
    SetPriorityClass
    SwitchToThread
    CreateWaitableTimerExW
    SetWaitableTimer
    OpenProcess
    QueryFullProcessImageNameW
    Sleep
    GetCommandLineW
    ExitProcess
    DuplicateHandle
    GetLastError
    GetTickCount64
    CreateEventW
    SetEvent
'@ | Set-Content -Encoding Ascii (Join-Path $build 'kernel32.def')

@'
LIBRARY user32.dll
EXPORTS
    GetWindowRect
    GetClientRect
    GetWindowLongW
    SetWindowLongPtrW
    CallWindowProcW
    MonitorFromWindow
    GetMonitorInfoW
    EnumDisplaySettingsW
    ChangeDisplaySettingsExW
    EnumWindows
    IsWindowVisible
    IsIconic
    GetWindowThreadProcessId
    GetClassNameW
    SetWindowPos
    GetForegroundWindow
    wsprintfA
    RegisterClassExW
    CreateWindowExW
    ShowWindow
    UpdateWindow
    PeekMessageW
    GetMessageW
    TranslateMessage
    DispatchMessageW
    DefWindowProcW
    PostMessageW
    PostQuitMessage
    DestroyWindow
    GetWindow
    SetTimer
    KillTimer
'@ | Set-Content -Encoding Ascii (Join-Path $build 'user32.def')

& $dlltool -m i386:x86-64 -d (Join-Path $build 'kernel32.def') -l (Join-Path $build 'kernel32.lib')
& $dlltool -m i386:x86-64 -d (Join-Path $build 'user32.def')   -l (Join-Path $build 'user32.lib')

# 1. Build dxgi.dll (EXOSKELETON-0 Layer-1 Video + Audio + RT Kernel)
& $clang --target=x86_64-pc-windows-msvc -O2 -msse2 -Wall -Wextra -masm=intel `
    -fno-exceptions -fno-rtti -ffreestanding -fno-stack-protector -mno-stack-arg-probe `
    -fno-builtin -c (Join-Path $root 'exoskeleton.cpp') -o (Join-Path $build 'exoskeleton.obj')
if ($LASTEXITCODE -ne 0) { throw "clang++ exoskeleton.cpp failed ($LASTEXITCODE)" }

$outDll = Join-Path $build 'dxgi.dll'
& $lld /DLL /ENTRY:DllMain /SUBSYSTEM:WINDOWS /MACHINE:X64 `
    "/DEF:$(Join-Path $root 'dxgi.def')" `
    "/OUT:$outDll" `
    (Join-Path $build 'exoskeleton.obj') `
    (Join-Path $build 'kernel32.lib') `
    (Join-Path $build 'user32.lib')
if ($LASTEXITCODE -ne 0) { throw "lld-link dxgi.dll failed ($LASTEXITCODE)" }

# 2. Build singularity_watchdog.exe (3 KB zero-CPU portrait restore watchdog)
& $clang --target=x86_64-pc-windows-msvc -O2 -Wall -Wextra `
    -fno-exceptions -fno-rtti -ffreestanding -fno-stack-protector -mno-stack-arg-probe `
    -fno-builtin -c (Join-Path $root 'singularity_watchdog.cpp') -o (Join-Path $build 'singularity_watchdog.obj')
if ($LASTEXITCODE -ne 0) { throw "clang++ singularity_watchdog.cpp failed ($LASTEXITCODE)" }

$outWd = Join-Path $build 'singularity_watchdog.exe'
& $lld /ENTRY:mainCRTStartup /SUBSYSTEM:WINDOWS /MACHINE:X64 `
    "/OUT:$outWd" `
    (Join-Path $build 'singularity_watchdog.obj') `
    (Join-Path $build 'kernel32.lib') `
    (Join-Path $build 'user32.lib')
if ($LASTEXITCODE -ne 0) { throw "lld-link singularity_watchdog.exe failed ($LASTEXITCODE)" }

$dllHash = (Get-FileHash $outDll -Algorithm SHA256).Hash
$wdHash  = (Get-FileHash $outWd  -Algorithm SHA256).Hash
$gitRev  = ''
try { $gitRev = (& git -C $root rev-parse --short HEAD 2>$null).Trim() } catch {}
$manifest = [ordered]@{
    version    = '5.3'
    gitCommit  = $gitRev
    builtUtc   = (Get-Date).ToUniversalTime().ToString('o')
    dxgiDll    = [ordered]@{ size = (Get-Item $outDll).Length; sha256 = $dllHash }
    watchdog   = [ordered]@{ size = (Get-Item $outWd).Length;  sha256 = $wdHash }
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 (Join-Path $build 'exoskeleton-build.json')
Write-Output "BUILT: $outDll ($((Get-Item $outDll).Length) bytes) SHA256=$dllHash"
Write-Output "BUILT: $outWd ($((Get-Item $outWd).Length) bytes) SHA256=$wdHash"
& $readobj --coff-exports $outDll | Select-String -Pattern 'Name:|Ordinal:'

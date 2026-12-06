param(
    [ValidateRange(1,64)][int]$Jobs = 8,
    [string]$SdkUrl = 'https://github.com/rexglue/rexglue-sdk.git'
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$revision = 'c94f5ebdcb3c9d1a460ca48e04f9758448f8d518'
$sdk = Join-Path $root 'third_party\rexglue-sdk'

function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Program failed with exit code $LASTEXITCODE."
    }
}

function Apply-LocalPatch {
    param([string]$Repo, [string]$Patch)
    if ((Get-Item -LiteralPath $Patch).Length -eq 0) {
        Write-Host "Empty patch, skipping: $Patch"
        return
    }
    $previousPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'SilentlyContinue'
        & git -C $Repo apply --reverse --check $Patch 2>$null
        $reverseExitCode = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previousPreference
    }
    if ($reverseExitCode -eq 0) {
        Write-Host "Already applied: $Patch"
        return
    }
    Invoke-Checked git @('-C',$Repo,'apply','--check',$Patch)
    Invoke-Checked git @('-C',$Repo,'apply',$Patch)
}

Push-Location $root
try {
    foreach ($tool in @('git','cmake','ninja','clang','clang++','lld-link','rc','link')) {
        if (!(Get-Command $tool -ErrorAction SilentlyContinue)) {
            throw "Missing $tool. Use x64 Native Tools Command Prompt with the required tools on PATH."
        }
    }

    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
        throw 'Run this from x64 Native Tools Command Prompt for Visual Studio.'
    }

    foreach ($file in @('game\default.xex','game\d02.dat','game\d03.dat',
        'game\d04.dat','game\d05.dat','generated\rexglue.cmake',
        'patches\rexglue-runtime.patch','patches\libmspack-windows.patch',
        'src\windows_boot_app.cpp','src\bk_settings_menu.h','src\bk_pc.ico',
        'src\bk_pc.rc','bk_config.toml','bk_gapfill_thunks.toml',
        'bk_jumptable_fix.toml','bk_switch_tables.toml')) {
        if (!(Test-Path -LiteralPath (Join-Path $root $file) -PathType Leaf)) {
            throw "Missing required file: $file"
        }
    }
    if (!(Test-Path -LiteralPath (Join-Path $root 'game\data') -PathType Container)) {
        throw 'Place your compatible extracted game files in the game folder first.'
    }

    Write-Host 'Input executable SHA256:'
    Get-FileHash -LiteralPath (Join-Path $root 'game\default.xex') -Algorithm SHA256 |
        Select-Object -ExpandProperty Hash

    if (!(Test-Path -LiteralPath $sdk)) {
        New-Item -ItemType Directory -Force (Split-Path -Parent $sdk) | Out-Null
        Invoke-Checked git @('clone','--no-checkout',$SdkUrl,$sdk)
        Invoke-Checked git @('-C',$sdk,'config','core.symlinks','false')
        Invoke-Checked git @('-C',$sdk,'checkout','--detach',$revision)
    }

    if (!(Test-Path -LiteralPath (Join-Path $sdk '.git'))) {
        throw 'Existing SDK folder is not a Git checkout. Inspect it manually.'
    }
    $actual = (& git -C $sdk rev-parse HEAD)
    if ($LASTEXITCODE -ne 0 -or "$actual".Trim() -ne $revision) {
        throw 'SDK revision mismatch. Use a fresh checkout of the pinned revision.'
    }
    Invoke-Checked git @('-C',$sdk,'-c','core.symlinks=false','submodule','update','--init','--recursive')
    Apply-LocalPatch $sdk (Join-Path $root 'patches\rexglue-runtime.patch')
    Apply-LocalPatch (Join-Path $sdk 'thirdparty\libmspack') (Join-Path $root 'patches\libmspack-windows.patch')

    Push-Location $sdk
    try {
        Invoke-Checked cmake @('--preset','win-amd64','-DREXGLUE_USE_VULKAN=ON','-DREXGLUE_USE_D3D12=OFF','-DREXGLUE_BUILD_TESTS=OFF')
        Invoke-Checked cmake @('--build','out/build/win-amd64','--config','Release','--parallel',"$Jobs")
        Invoke-Checked cmake @('--install','out/build/win-amd64','--config','Release')
    } finally { Pop-Location }

    $sdkOut = Join-Path $sdk 'out\win-amd64\Release'
    $codegen = Join-Path $sdkOut 'rexglue.exe'
    if (!(Test-Path -LiteralPath $codegen -PathType Leaf)) {
        throw "SDK code generator not found: $codegen"
    }
    Invoke-Checked $codegen @('codegen','beautiful_katamari_manifest.toml')
    if (!(Test-Path -LiteralPath 'generated\default\sources.cmake' -PathType Leaf)) {
        throw 'Code generation did not produce sources.cmake.'
    }

    $prefix = (Join-Path $sdk 'out\install\win-amd64').Replace('\','/')
    Invoke-Checked cmake @('--preset','win-amd64-release',
        "-DCMAKE_PREFIX_PATH=$prefix",
        '-DCMAKE_LINKER_TYPE=LLD',
        '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG',
        '-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF',
        '-DREXGLUE_RECOMP_DEBUG_INFO=none')
    Invoke-Checked cmake @('--build','out/build/win-amd64-release','--config','Release',
        '--target','beautiful_katamari','--parallel',"$Jobs")

    $bin = Join-Path $root 'out\build\win-amd64-release'
    foreach ($file in @('rexruntime.dll','rexgpu-xenos.dll')) {
        Copy-Item -LiteralPath (Join-Path $sdkOut $file) -Destination $bin -Force
    }
    if (!(Test-Path -LiteralPath (Join-Path $bin 'beautiful_katamari.exe'))) {
        throw 'Game executable was not found.'
    }
    Write-Host "Build complete: $bin" -ForegroundColor Green
    Write-Host 'Run the executable and choose your own game folder when prompted.'
} finally { Pop-Location }

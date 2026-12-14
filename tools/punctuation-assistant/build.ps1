param([string]$Zig = 'zig')
$ErrorActionPreference = 'Stop'
$compiler = (Get-Command $Zig -CommandType Application).Source
$work = Join-Path $PSScriptRoot 'build'
$dist = Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Force -Path $work, $dist | Out-Null

function Invoke-Zig {
    & $compiler @args
    if ($LASTEXITCODE -ne 0) { throw "Zig failed ($LASTEXITCODE) $args" }
}

Push-Location $work
try {
    $flags = @('c++', '-std=c++17', '-Os', '-s', '-nostdlib++', '-fno-exceptions', '-fno-rtti')
    Invoke-Zig @flags ../src/make-icon.cpp -lole32 -lwindowscodecs -o make-icon.exe
    & .\make-icon.exe
    if ($LASTEXITCODE -ne 0) { throw 'Icon generation failed' }

    Copy-Item ../resources/app.rc . -Force
    Invoke-Zig rc app.rc app.res
    Invoke-Zig @flags '-Wl,--subsystem,windows' ../src/main.cpp app.res -luser32 -lshell32 -limm32 -ladvapi32 -o app.exe
    Copy-Item app.exe (Join-Path $dist '标点助手.exe') -Force
}
finally {
    Pop-Location
}

# dev-shell.ps1 - prepara o terminal pra compilar o ReXGlue SDK e o port.
# Uso (com o ponto na frente, pra valer na sessão atual):
#     . .\dev-shell.ps1
# Não altera o PATH do sistema; só o desta janela do PowerShell.

# 1) Tira devkitPro / MSYS2 / Cygwin / Git-bash do PATH (o cmake deles se
#    identifica como "MSYS" e desativa os presets win-*).
$env:PATH = ($env:PATH -split ';' | Where-Object {
    $_ -and $_ -notmatch 'devkitPro|msys|cygwin|mingw|Git\\usr\\bin'
}) -join ';'

# 2) Acha o Visual Studio mais novo que tenha o componente Clang.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    Write-Error 'Visual Studio Installer não encontrado (vswhere.exe). Instale o Visual Studio 2026.'
    return
}
$vs = & $vswhere -latest -prerelease -products * `
    -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath
if (-not $vs) {
    Write-Host 'Instalações do Visual Studio encontradas:' -ForegroundColor Yellow
    & $vswhere -all -prerelease -products * -property displayName
    Write-Error ('Nenhuma tem o componente "C++ Clang Compiler for Windows". ' +
                 'Abra o Visual Studio Installer > Modificar > Componentes individuais e marque-o ' +
                 '(e também "Desktop development with C++").')
    return
}
Write-Host "Visual Studio: $vs"

# 3) Entra no Developer Shell x64 (MSVC, Windows SDK, CMake e Ninja do VS).
& (Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null

# 4) Garante o clang do VS na frente do PATH.
$llvm = Join-Path $vs 'VC\Tools\Llvm\x64\bin'
if (Test-Path $llvm) { $env:PATH = "$llvm;$env:PATH" }

# 5) Confere as ferramentas.
$clangLine = (& clang --version | Select-Object -First 1)
$cmakeLine = (& cmake --version | Select-Object -First 1)
Write-Host "clang : $clangLine  ($((Get-Command clang).Source))"
Write-Host "cmake : $cmakeLine  ($((Get-Command cmake).Source))"
Write-Host "ninja : $((Get-Command ninja).Source)"
if ($clangLine -match 'version (\d+)' -and [int]$Matches[1] -lt 20) {
    Write-Warning ('O ReXGlue precisa de Clang 20 ou mais novo. O VS 2022 traz o Clang 19; ' +
                   'use o VS 2026 ou instale o LLVM 20+ e coloque o bin dele no PATH.')
} else {
    Write-Host 'Pronto. Agora: cmake --preset win-amd64; cmake --build --preset win-amd64-release' -ForegroundColor Green
}

# build.ps1 - builds both versions of femTomas on Windows
#   femtomas.exe      console version
#   femtomas_gui.exe  GUI version (Dear ImGui + SDL2)
#
# Run from PowerShell:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1
#
# Needs g++ (e.g. WinLibs). The first run downloads SDL2 for MinGW (~10 MB).

Set-Location $PSScriptRoot
$ProgressPreference = "SilentlyContinue"   # makes the download much faster

$core = @("isa.cpp", "parser.cpp", "config.cpp", "tomasulo.cpp")

# ---------------- console version ----------------
Write-Host "Building console version (femtomas.exe)..."
g++ -std=c++17 -O2 -o femtomas.exe main.cpp @core
if ($LASTEXITCODE -ne 0) { Write-Host "Console build FAILED"; exit 1 }

# ---------------- SDL2 (first time only) ----------------
$sdlVersion = "2.30.10"
$sdlDir = "gui\SDL2-$sdlVersion\x86_64-w64-mingw32"
if (-not (Test-Path $sdlDir)) {
    Write-Host "Downloading SDL2 $sdlVersion (first time only)..."
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $url = "https://github.com/libsdl-org/SDL/releases/download/release-$sdlVersion/SDL2-devel-$sdlVersion-mingw.zip"
    Invoke-WebRequest $url -OutFile "gui\SDL2.zip"
    Expand-Archive "gui\SDL2.zip" -DestinationPath "gui" -Force
    Remove-Item "gui\SDL2.zip"
}

# ---------------- GUI version ----------------
Write-Host "Building GUI version (femtomas_gui.exe) - takes about 30 seconds..."
$imgui = Get-ChildItem "gui\imgui\*.cpp" | ForEach-Object { $_.FullName }
g++ -std=c++17 -O2 "-I$sdlDir\include\SDL2" -o femtomas_gui.exe gui\gui_main.cpp @imgui @core `
    "-L$sdlDir\lib" -lmingw32 -lSDL2main -lSDL2 -mwindows
if ($LASTEXITCODE -ne 0) { Write-Host "GUI build FAILED"; exit 1 }

Copy-Item "$sdlDir\bin\SDL2.dll" . -Force   # the .exe needs this DLL next to it
Write-Host ""
Write-Host "Done!  Run:  .\femtomas_gui.exe     or     .\femtomas.exe ..\Test\test2_loop.asm --data ..\Test\test2_loop.dat"

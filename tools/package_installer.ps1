<#
.SYNOPSIS
Builds the launcher's installer, installer\Output\CoreOfLightSetup-<version>.exe (#17, step 1).

.DESCRIPTION
Stages into installer\staging (not in the repository):
- out\build\release\coreoflight.exe (build it first),
- the Visual C++ runtime DLLs it needs, from this PC's Visual Studio (VC\Redist\MSVC\*\x64),
- with -Games, the newest <Repo>Setup-*.exe of each game from the repositories next to this one
  (<Tools>\<Repo>\<Repo>\installer\Output, the developer layout FindSetup knows too), so the
  installed launcher can set the games up without a "games" folder of its own.
-WithoutCoop leaves the online co-op program out (GitHub's own build, .github/workflows/windows-build.yml).
Then packs the portable launcher, installer\Output\CoreOfLightPortable-<version>.zip (#46), and runs
Inno Setup's ISCC with the version from CMakeLists.txt (COREOFLIGHT_VERSION).
#>
param([switch]$Games, [switch]$WithoutCoop)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$staging = Join-Path $repo "installer\staging"

$cmake = Get-Content -Raw (Join-Path $repo "CMakeLists.txt")
if ($cmake -notmatch 'set\(COREOFLIGHT_VERSION "([^"]+)"\)') { throw "COREOFLIGHT_VERSION not found in CMakeLists.txt" }
$version = $Matches[1]

$exe = Join-Path $repo "out\build\release\coreoflight.exe"
if (-not (Test-Path $exe)) { throw "$exe is missing: build the release first" }

if (Test-Path $staging) { Remove-Item -Recurse -Force $staging }
New-Item -ItemType Directory -Force (Join-Path $staging "games") | Out-Null
Copy-Item $exe $staging
# The launcher's fallback font (Noto Sans, SIL OFL) for where Windows' Segoe UI isn't there (Wine / Proton).
Copy-Item -Recurse (Join-Path $repo "fonts") (Join-Path $staging "fonts")
# The licenses of the code built into the exe that ask for their notice to go with it (Dear ImGui MIT, zstd BSD;
# ZArchive's MIT-0 doesn't, it comes along anyway; #166), from the submodules themselves.
New-Item -ItemType Directory -Force (Join-Path $staging "licenses") | Out-Null
foreach ($l in @(@("thirdparty\imgui\LICENSE.txt", "imgui.txt"), @("thirdparty\zstd\LICENSE", "zstd.txt"),
                 @("thirdparty\zarchive\LICENSE", "zarchive.txt"))) {
  $from = Join-Path $repo $l[0]
  if (-not (Test-Path $from)) { throw "$from is missing: git submodule update --init" }
  Copy-Item $from (Join-Path $staging "licenses\$($l[1])")
}

# The online co-op add-on (Play together), built in its own checkout next to this one, with the notices of the
# libraries in it. It needs the CRT DLLs too: a program looks for them in its own folder, not in the launcher's.
if (-not $WithoutCoop) {
  $coop = Join-Path (Split-Path -Parent (Split-Path -Parent $repo)) "SkylandersCoop\SkylandersCoop"
  if ($env:SKYLANDERS_TOOLS) { $coop = Join-Path $env:SKYLANDERS_TOOLS "SkylandersCoop\SkylandersCoop" }
  $coopExe = Join-Path $coop "out\build\skylanders_coop.exe"
  if (-not (Test-Path $coopExe)) { throw "$coopExe is missing: build the co-op add-on first (its build.cmd)" }
  New-Item -ItemType Directory -Force (Join-Path $staging "coop") | Out-Null
  Copy-Item $coopExe (Join-Path $staging "coop")
  $dc = "thirdparty\libdatachannel"
  foreach ($l in @(@("$dc\LICENSE", "libdatachannel.txt"), @("$dc\deps\libjuice\LICENSE", "libjuice.txt"),
                   @("$dc\deps\libsrtp\LICENSE", "libsrtp.txt"), @("$dc\deps\plog\LICENSE", "plog.txt"),
                   @("$dc\deps\usrsctp\LICENSE.md", "usrsctp.txt"), @("thirdparty\mbedtls\LICENSE", "mbedtls.txt"),
                   @("thirdparty\opus\COPYING", "opus.txt"), @("thirdparty\sdl3\LICENSE.txt", "sdl3.txt"))) {
    $from = Join-Path $coop $l[0]
    if (-not (Test-Path $from)) { throw "$from is missing: git submodule update --init --recursive" }
    Copy-Item $from (Join-Path $staging "licenses\$($l[1])")
  }

  # libdatachannel and libjuice are MPL 2.0: whoever gets the program is told where their source is. The add-on builds
  # one file of libjuice changed (its cmake\PatientIce.cmake: more time for the reply code), so that file goes along.
  $juice = Join-Path $coop "out\build\patient_ice\agent.c"
  if (-not (Test-Path $juice)) { throw "$juice is missing: build the co-op add-on first (its build.cmd)" }
  if ((Get-Item $juice).LastWriteTime -gt (Get-Item $coopExe).LastWriteTime) { throw "$coopExe is older than its libjuice: build it again" }
  Copy-Item $juice (Join-Path $staging "licenses\libjuice-agent.c")
  $sources = "The online co-op program (coop\skylanders_coop.exe) uses these two libraries. Their source code is below. One file of libjuice, src/agent.c, is changed to leave more time for the reply code; the changed file is libjuice-agent.c next to this text, under the Mozilla Public License 2.0 like the original.`r`n"
  foreach ($s in @(@($dc, "https://github.com/paullouisageneau/libdatachannel"),
                   @("$dc\deps\libjuice", "https://github.com/paullouisageneau/libjuice"))) {
    $commit = git -C (Join-Path $coop $s[0]) rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw "no commit for $($s[0])" }
    if (git -C (Join-Path $coop $s[0]) status --porcelain) { throw "$($s[0]) has local changes: MPL asks to publish them" }
    $sources += "$($s[1])/tree/$commit`r`n"
  }
  [System.IO.File]::WriteAllText((Join-Path $staging "licenses\coop-sources.txt"), $sources)
}

# The CRT DLLs of the newest MSVC redist folder of any Visual Studio 2022 edition.
$crt = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT" -Directory -ErrorAction SilentlyContinue |
  Sort-Object FullName -Descending | Select-Object -First 1
if (-not $crt) { throw "No Visual C++ redist folder (VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT) found" }
foreach ($dll in "msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll") {
  Copy-Item (Join-Path $crt.FullName $dll) $staging
  if (-not $WithoutCoop) { Copy-Item (Join-Path $crt.FullName $dll) (Join-Path $staging "coop") }
}
if (-not $WithoutCoop) { Copy-Item (Join-Path $crt.FullName "msvcp140_atomic_wait.dll") (Join-Path $staging "coop") }

if ($Games) {
  $tools = Split-Path -Parent (Split-Path -Parent $repo)
  foreach ($r in "SSARecomp", "GiantsRecomp", "SwapForceRecomp", "TrapTeamRecomp", "SuperChargersRecomp", "ImaginatorsRecomp") {
    $setup = Get-ChildItem (Join-Path $tools "$r\$r\installer\Output") -Filter "${r}Setup-*.exe" -ErrorAction SilentlyContinue |
      Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($setup) { Copy-Item $setup.FullName (Join-Path $staging "games") } else { Write-Warning "$r : no setup found" }
  }
}

# The portable launcher (#46, src/portable.h): the same files without the games' setups, with
# portable.txt next to the exe, as installer\Output\CoreOfLightPortable-<version>.zip. Entry names
# with forward slashes (Compress-Archive of Windows PowerShell 5 writes backslashes).
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$output = Join-Path $repo "installer\Output"
New-Item -ItemType Directory -Force $output | Out-Null
$zipPath = Join-Path $output "CoreOfLightPortable-$version.zip"
if (Test-Path $zipPath) { Remove-Item $zipPath }
$zip = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
  foreach ($f in Get-ChildItem $staging -Recurse -File) {
    $name = $f.FullName.Substring($staging.Length + 1).Replace('\', '/')
    if ($name.StartsWith("games/")) { continue }
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $f.FullName, $name,
      [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
  }
  $writer = New-Object System.IO.StreamWriter($zip.CreateEntry("portable.txt").Open())
  $writer.Write("This copy of Skylanders: Core of Light runs from this folder and updates itself from the`r`n" +
                "release's portable ZIP instead of the setup. Keep this file next to coreoflight.exe.`r`n" +
                "Your figures, saves and settings are in Documents\Skylanders, as with the setup.`r`n")
  $writer.Dispose()
} finally {
  $zip.Dispose()
}
Get-Item $zipPath | Select-Object Name, Length

$iscc = "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) { $iscc = Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe" }
if (-not (Test-Path $iscc)) { throw "ISCC.exe not found: install Inno Setup 6 (winget install JRSoftware.InnoSetup)" }
# 0.9.0-beta.1 -> 0.9.0.1, as in the launcher's own file properties (CMakeLists.txt).
$numbers = if ($version -match '^(\d+\.\d+\.\d+)(?:-beta\.(\d+))?$') { "$($Matches[1]).$([int]$Matches[2])" } else { throw "version $version ?" }
& $iscc "/DMyAppVersion=$version" "/DMyAppVersionNumbers=$numbers" (Join-Path $repo "installer\CoreOfLight.iss") | Select-Object -Last 3
if ($LASTEXITCODE -ne 0) { throw "ISCC failed" }
# "Core of Light" and the version without the blanks Inno Setup leaves behind them: SignPath compares them exactly.
& (Join-Path $PSScriptRoot "trim_setup_properties.ps1") (Join-Path $repo "installer\Output\CoreOfLightSetup-$version.exe")
Get-Item (Join-Path $repo "installer\Output\CoreOfLightSetup-$version.exe") | Select-Object Name, Length

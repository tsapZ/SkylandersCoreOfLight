# hub_keys.ps1 -Docs <scratch documents> -Out <shot folder> -Keys "F,R,E,E,shot:name,...": the
# launcher (this repository's out\build\release) on a scratch Documents copy, always --offline (no
# releases, nothing downloaded or installed), driven by posted key presses (virtual key names or
# numbers), mouse steps and window captures at "shot:<name>". Waits are milliseconds (wait:700).
# rclick moves the real mouse: only while nobody uses the PC. -X 20000 puts the window off screen.
#
# The keyboard keys (launcher_ui.cpp / file_browser.cpp, 2026-11-20; the pad's letters are NOT the keys: X on the
# pad is D here, twice a run went for nothing on a guessed key). Each screen's footer names its keys too.
#   start screen: Enter play, Tab settings of the chosen game, D add a disc (file browser), F figures,
#                 E achievements, S saves, P profiles, Q launcher settings, Left/Right the card, Esc quit
#   file browser: Up/Down, Enter open / add, Y find my discs, Backspace or Esc back, PageUp/PageDown
#   settings:     Q/E page, Up/Down row, Left/Right or Enter change, Y save, Esc back
param([Parameter(Mandatory = $true)][string]$Docs, [Parameter(Mandatory = $true)][string]$Out,
      [Parameter(Mandatory = $true)][string]$Keys, [string]$Extra = "", [string]$Exe = "",
      [string]$Size = "", [int]$X = 0)
# An unknown key name ended a run in the middle, its later pictures missing (RETURN for ENTER, 2026-12-15): said first.
$known = "^(LEFT|UP|RIGHT|DOWN|ENTER|ESC|BACK|SPACE|TAB|HOME|END|PAGEUP|PAGEDOWN|F2|[A-Z0-9]|\d+|(shot|wait|move|click|rclick|wheel):.+)$"
$bad = @($Keys.Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ -notmatch $known })
if ($bad) { throw "unknown keys: $($bad -join ', ') (names: LEFT UP RIGHT DOWN ENTER ESC BACK SPACE TAB HOME END PAGEUP PAGEDOWN F2, a letter, a key number)" }
$exe = if ($Exe) { $Exe } else { (Resolve-Path (Join-Path $PSScriptRoot "..\..\out\build\release\coreoflight.exe")).Path }
if ($Docs -match '\\Documents\\?$') { throw "-Docs must be a scratch folder, not the real Documents" }
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class W5 {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool repaint);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT p);
  [DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr h, uint flags);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
New-Item -ItemType Directory -Force $Out | Out-Null
# The settings files of the games this PC has installed (their uninstall entries): kept here and put back if the run
# changed them. A launcher older than the fix (games.cpp InstalledByEntry, skipped with --documents) finds an installed
# game by its entry even on stand-in data, and on 2026-11-26 a keyboard page test wrote keys into the owner's real
# Trap Team settings (put back from an export copy).
$ownSettings = @{}
foreach ($root in "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall", "HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall") {
  Get-ChildItem $root -ErrorAction SilentlyContinue | ForEach-Object { Get-ItemProperty $_.PSPath } |
    Where-Object { $_.DisplayName -match 'Recompiled' -and $_.InstallLocation -and (Test-Path -LiteralPath $_.InstallLocation) } |
    ForEach-Object {
      Get-ChildItem -LiteralPath $_.InstallLocation -Filter *.toml -File | ForEach-Object {
        $ownSettings[$_.FullName] = @{ Bytes = [IO.File]::ReadAllBytes($_.FullName); Time = $_.LastWriteTimeUtc }
      }
    }
}
# The graphics card claimed for the run (gpu_claim.ps1): the launcher draws with it, and a test may start a game.
. (Join-Path $PSScriptRoot "gpu_claim.ps1")
$gpuClaim = Enter-GpuClaim "launcher test"
try {
# Off screen it never takes the keyboard either: on 2026-12-22 it had the focus while the PC's owner typed, and their Enter
# started a game. A launcher from before 0.8.0-beta.6 has no --test_window and would end on it.
$quiet = ""
if ($X -ge 10000) {
  if ([Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($exe)).Contains("--test_window")) { $quiet = "--test_window" }
  else { Write-Warning "this launcher has no --test_window: it takes the keyboard while it runs" }
}
$p = Start-Process -FilePath $exe -ArgumentList "--offline $quiet --documents=$Docs $Extra" -PassThru
Start-Sleep -Seconds 3
for ($i = 0; $i -lt 30; $i++) { $p.Refresh(); $h = $p.MainWindowHandle; if ($h -ne [IntPtr]::Zero) { break }; Start-Sleep -Milliseconds 500 }
Start-Sleep -Seconds 1
if ($Size) { $wh = $Size.Split("x"); [W5]::MoveWindow($h, $X, 0, [int]$wh[0], [int]$wh[1], $true) | Out-Null; Start-Sleep -Milliseconds 800 }
function Shot([string]$name) {
  $r = New-Object W5+RECT; [W5]::GetClientRect($h, [ref]$r) | Out-Null
  $bmp = New-Object System.Drawing.Bitmap ([Math]::Max(1, $r.R - $r.L)), ([Math]::Max(1, $r.B - $r.T))
  $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
  [W5]::PrintWindow($h, $dc, 3) | Out-Null
  $g.ReleaseHdc($dc); $g.Dispose(); $bmp.Save((Join-Path $Out "$name.png")); $bmp.Dispose()
}
$names = @{ "LEFT" = 37; "UP" = 38; "RIGHT" = 39; "DOWN" = 40; "ENTER" = 13; "ESC" = 27; "BACK" = 8; "SPACE" = 32; "TAB" = 9;
            "HOME" = 36; "END" = 35; "PAGEUP" = 33; "PAGEDOWN" = 34; "F2" = 113 }
foreach ($k in $Keys.Split(",")) {
  $k = $k.Trim()
  if ($k.StartsWith("shot:")) { Start-Sleep -Milliseconds 700; Shot $k.Substring(5); continue }
  if ($k.StartsWith("wait:")) { Start-Sleep -Milliseconds ([int]$k.Substring(5)); continue }
  # Mouse, in client pixels: move:x;y, click:x;y (left button), wheel:n (notches, + up). Posted messages: ImGui's Win32
  # backend takes the real cursor while the launcher has focus, so a click: on a list row chose nothing (2026-12-18,
  # six runs on the Saves screen). For clicks that must land, rclick (below).
  if ($k -match '^(move|click):(\d+);(\d+)$') {
    $lp = [IntPtr](([int]$Matches[3] -shl 16) -bor [int]$Matches[2])
    [W5]::PostMessage($h, 0x200, [IntPtr]0, $lp) | Out-Null
    Start-Sleep -Milliseconds 150
    if ($Matches[1] -eq "click") {
      [W5]::PostMessage($h, 0x201, [IntPtr]1, $lp) | Out-Null
      Start-Sleep -Milliseconds 100
      [W5]::PostMessage($h, 0x202, [IntPtr]0, $lp) | Out-Null
    }
    Start-Sleep -Milliseconds 400
    continue
  }
  # A real click (the cursor put there for it, then back): rclick:x;y in client pixels.
  if ($k -match '^rclick:(\d+);(\d+)$') {
    $saved = New-Object W5+POINT; [W5]::GetCursorPos([ref]$saved) | Out-Null
    $pt = New-Object W5+POINT; $pt.X = [int]$Matches[1]; $pt.Y = [int]$Matches[2]; [W5]::ClientToScreen($h, [ref]$pt) | Out-Null
    # Only onto the launcher: a real click lands in whatever window is at that point (an off-screen window, -X, or
    # another one in front would take it). Brought to the front once, else the click is left out (2026-11-29).
    $under = [W5]::GetAncestor([W5]::WindowFromPoint($pt), 2)
    if ($under -ne $h) { [W5]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 400; $under = [W5]::GetAncestor([W5]::WindowFromPoint($pt), 2) }
    if ($under -ne $h) { "rclick $($Matches[1]);$($Matches[2]) left out: the launcher isn't the window at that point"; continue }
    [W5]::SetCursorPos($pt.X, $pt.Y) | Out-Null; Start-Sleep -Milliseconds 150
    [W5]::mouse_event(0x0002, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80; [W5]::mouse_event(0x0004, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 250; [W5]::SetCursorPos($saved.X, $saved.Y) | Out-Null
    Start-Sleep -Milliseconds 300
    continue
  }
  if ($k -match '^wheel:(-?\d+)$') {
    $delta = [int]$Matches[1] * 120
    [W5]::PostMessage($h, 0x20A, [IntPtr]([int64]($delta -band 0xFFFF) -shl 16), [IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 400
    continue
  }
  $vk = if ($names.ContainsKey($k.ToUpper())) { $names[$k.ToUpper()] } elseif ($k -match '^\d\d+$') { [int]$k } else { [int][char]$k.ToUpper() }
  [W5]::PostMessage($h, 0x100, [IntPtr]$vk, [IntPtr]0) | Out-Null
  Start-Sleep -Milliseconds 120
  [W5]::PostMessage($h, 0x101, [IntPtr]$vk, [IntPtr]0xC0000001) | Out-Null
  Start-Sleep -Milliseconds 450
}
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
"done"
} finally {
  Exit-GpuClaim $gpuClaim
  if ($p) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 500 }
  foreach ($file in $ownSettings.Keys) {
    $kept = $ownSettings[$file]
    $now = if (Test-Path -LiteralPath $file) { [IO.File]::ReadAllBytes($file) } else { $null }
    if ($null -eq $now -or [Convert]::ToBase64String($now) -ne [Convert]::ToBase64String($kept.Bytes)) {
      [IO.File]::WriteAllBytes($file, $kept.Bytes)
      (Get-Item -LiteralPath $file).LastWriteTimeUtc = $kept.Time
      Write-Warning "hub_keys: the run changed this PC's own $file; put back as it was"
      "RESTORED $file"
    }
  }
}

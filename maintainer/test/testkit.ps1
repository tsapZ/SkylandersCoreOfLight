# testkit.ps1: what the test scripts share (dot-source it). A test run never touches the real saves
# or figures: the game gets its own user data folder (with -Save a copy of the real saves) and the
# route's figures come from a copy of Documents\Skylanders\Figures.
#
# Layout: <Tools>\<Repo>\<Repo> for each game (found from this file's place, SKYLANDERS_TOOLS
# overrides it); runs go to SKYLANDERS_WORK, by default %LOCALAPPDATA%\SkylandersDev\runs.

$script:Tools = if ($env:SKYLANDERS_TOOLS) { $env:SKYLANDERS_TOOLS } else { (Resolve-Path (Join-Path $PSScriptRoot "..\..\..\..")).Path }
$script:Work = if ($env:SKYLANDERS_WORK) { $env:SKYLANDERS_WORK } else { Join-Path $env:LOCALAPPDATA "SkylandersDev" }
$script:Skylanders = Join-Path ([Environment]::GetFolderPath("MyDocuments")) "Skylanders"
$script:Games = [ordered]@{
  SSARecomp           = @{ Name = "Spyro's Adventure"; Exe = "ssarecompiled" }
  GiantsRecomp        = @{ Name = "Giants"; Exe = "giantsrecompiled" }
  SwapForceRecomp     = @{ Name = "Swap Force"; Exe = "swapforcerecompiled" }
  TrapTeamRecomp      = @{ Name = "Trap Team"; Exe = "trapteamrecompiled" }
  SuperChargersRecomp = @{ Name = "SuperChargers"; Exe = "superchargersrecompiled" }
  ImaginatorsRecomp   = @{ Name = "Imaginators"; Exe = "imaginatorsrecompiled" }
}
# The graphics card's claim file (gpu_claim.ps1): every game run waits for another program's claim and writes its own.
. (Join-Path $PSScriptRoot "gpu_claim.ps1")
# The log lines that mean a crash, a hang or a broken start.
$script:TroublePattern = "invalid or unregistered|Unhandled|Crash: |exception C0|Fatal|assert|Could not set"

function Get-RepoDir([string]$Repo) {
  if (-not $script:Games.Contains($Repo)) { throw "unknown game repository '$Repo'" }
  Join-Path $script:Tools "$Repo\$Repo"
}

# A fresh run folder and user data folder for one test; -Save copies the real saves (not the shader
# cache or the save backups), so the run starts where the owner is. -Again keeps the saves and the figures the
# last run left there and clears only the rest (its pictures and log, the settings its menus route changed).
function New-TestRun([string]$Repo, [string]$Tool, [string]$Tag, [switch]$Save, [switch]$KeepCache, [switch]$Again) {
  $run = Join-Path $script:Work "runs\$Tool\$Tag"
  $ud = Join-Path $script:Work "userdata\$Tool`_$Repo"
  if ($Again) {
    if (-not (Test-Path "$run\figures") -or -not (Test-Path $ud)) { throw "-Again: no earlier run in $run" }
    Get-ChildItem $run | Where-Object { $_.Name -ne "figures" } | Remove-Item -Recurse -Force
    Get-ChildItem $ud -File -Filter *.toml | Remove-Item -Force
    return @{ Run = $run; UserData = $ud }
  }
  $cache = Join-Path $script:Work "userdata\cache_$Repo"
  if ($KeepCache -and (Test-Path "$ud\cache")) {
    if (Test-Path $cache) { Remove-Item -Recurse -Force $cache }
    Move-Item "$ud\cache" $cache
  }
  foreach ($d in $run, $ud) {
    if (Test-Path $d) { Remove-Item -Recurse -Force $d }
    New-Item -ItemType Directory -Force $d | Out-Null
  }
  if ($KeepCache -and (Test-Path $cache)) { Move-Item $cache "$ud\cache" }
  if ($Save) {
    $real = Join-Path $script:Skylanders $script:Games[$Repo].Name
    if (-not (Test-Path $real)) { throw "no saves at $real" }
    Get-ChildItem $real -Directory | Where-Object { $_.Name -notin "cache", "save-backup" } |
      ForEach-Object { Copy-Item -Recurse $_.FullName (Join-Path $ud $_.Name) }
  }
  @{ Run = $run; UserData = $ud }
}

function Get-RoutePath([string]$Route) {
  $path = if (Test-Path $Route) { $Route } else { Join-Path $PSScriptRoot "routes\$Route.txt" }
  if (-not (Test-Path $path)) { throw "no route '$Route'" }
  $path
}

# The route (an input script, see thirdparty/skylanders-portal/src/dev/input_script.h in a game)
# with {figures} pointing at a fresh copy of the figure folder, written into the run folder. -Then
# appends a second route (e.g. menus) in place of the first one's quit.
function Expand-Route([string]$Route, [string]$Run, [string]$Then = "", [switch]$KeepFigures) {
  $path = Get-RoutePath $Route
  $figures = Join-Path $Run "figures"
  $real = Join-Path $script:Skylanders "Figures"
  if ($KeepFigures) { }
  elseif (Test-Path $real) { Copy-Item -Recurse $real $figures } else { New-Item -ItemType Directory -Force $figures | Out-Null }
  # Comment lines are left out: the game's script reader splits at every ';', comments too.
  $lines = @(Get-Content $path | Where-Object { $_ -notmatch '^\s*#' })
  # -Then takes several, one after the other: "menus+menu_options".
  foreach ($next in $Then.Split("+") | Where-Object { $_ }) {
    $lines = @($lines | Where-Object { $_.Trim() -ne "quit" }) + @(Get-Content (Get-RoutePath $next) | Where-Object { $_ -notmatch '^\s*#' })
  }
  $lines = $lines | ForEach-Object { $_ -replace '\{figures\}', $figures }
  $out = Join-Path $Run "route.txt"
  [IO.File]::WriteAllLines($out, [string[]]$lines)
  $out
}

# A figure file that isn't there: the game logs "not placed" and the run goes on with whatever the portal holds. Four crash
# runs for a report of Slam Bam played Chop Chop that way (2026-12-17). Checked on the expanded route; a file the route makes
# itself with "newfigure <id> <variant> <file>" counts as there.
function Assert-RouteFigures([string]$Script) {
  $parts = @(Get-Content $Script | ForEach-Object { $_ -split ';' } | ForEach-Object { $_.Trim() })
  $made = @($parts | Where-Object { $_ -match '^newfigure\s+\d+\s+\d+\s+(.+)$' } | ForEach-Object { $Matches[1].Trim() })
  $missing = @($parts | Where-Object { $_ -match '^place\s+\d+\s+(.+)$' } | ForEach-Object { $Matches[1].Trim() } |
    Where-Object { $made -notcontains $_ -and -not (Test-Path -LiteralPath $_) })
  if ($missing.Count -gt 0) { throw "the route places figure files that aren't there: $($missing -join ', ')" }
}

# A route's header lines: "# save: yes", "# shots: ..." (comma-separated there),
# "# expect: <log text>, ..." (log lines the run must have, e.g. a menu that opened, or the level it ends in: a save
# route that hung in the title menu used to pass; a * stands for one word) and
# "# reject: <log text>, ..." (log lines it must not have, e.g. a fixed bug's message).
function Get-RouteHeader([string]$Route, [string]$Then = "") {
  $head = @{ Save = $false; Shots = ""; Expect = @(); Reject = @() }
  foreach ($r in @($Route) + $Then.Split("+") | Where-Object { $_ }) {
    foreach ($line in Get-Content (Get-RoutePath $r)) {
      if ($line -match '^#\s*save:\s*yes') { $head.Save = $true }
      if ($line -match '^#\s*shots:\s*(.*)$') { $head.Shots = $Matches[1] -replace ',', ';' }
      if ($line -match '^#\s*expect:\s*(.*)$') { $head.Expect += @($Matches[1].Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
      if ($line -match '^#\s*reject:\s*(.*)$') { $head.Reject += @($Matches[1].Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
    }
  }
  $head
}

# Window shots at the route's own "log shot <name>" marks, one second after each: the times come
# from adding up the commands before it (wait, tap 0.12 s, hold / stick their ms, fps its seconds).
# Empty without marks.
function Get-ScriptShots([string]$Script) {
  $t = 0.0; $last = 0.0; $steps = @()
  foreach ($cmd in ((Get-Content $Script) -join ";").Split(";")) {
    $w = $cmd.Trim() -split '\s+'
    switch ($w[0]) {
      "wait" { $t += [double]::Parse($w[1], [Globalization.CultureInfo]::InvariantCulture) }
      "tap" { $t += 0.12 }
      "key" { $t += 0.12 }
      "hold" { $t += [double]$w[2] / 1000 }
      "stick" { $t += [double]$w[3] / 1000 }
      "fps" { $t += [double]$w[1] }
      "log" {
        if ($w.Count -ge 3 -and $w[1] -eq "shot") {
          $at = $t + 1.0
          $steps += ("wait {0}; shot {1}" -f ([Math]::Round($at - $last, 2)).ToString([Globalization.CultureInfo]::InvariantCulture), $w[2])
          $last = $at
        }
      }
    }
  }
  $steps -join "; "
}

# The longest a route can take: its waits, holds and taps, and each waitfor's limit.
function Get-ScriptLength([string]$Script) {
  $t = 0.0
  foreach ($cmd in ((Get-Content $Script) -join ";").Split(";")) {
    $w = $cmd.Trim() -split '\s+'
    switch ($w[0]) {
      "wait" { $t += [double]::Parse($w[1], [Globalization.CultureInfo]::InvariantCulture) }
      "waitfor" { if ($w.Count -ge 3) { $t += [double]::Parse($w[2], [Globalization.CultureInfo]::InvariantCulture) } }
      "tap" { $t += 0.12 }
      "key" { $t += 0.12 }
      "hold" { $t += [double]$w[2] / 1000 }
      "stick" { $t += [double]$w[3] / 1000 }
      "fps" { $t += [double]$w[1] }
    }
  }
  $t
}

# A window picture of the running game (as run_scripted.ps1's "shot": 640 wide, overlays included). -Full keeps the
# window's own size (a route's "log shot <name> full"): picture faults (halos, blur, a grey block) need every pixel.
function Save-GameWindow([System.Diagnostics.Process]$Process, [string]$Path, [switch]$Full) {
  if (-not ("TestkitWindow" -as [type])) {
    Add-Type -AssemblyName System.Drawing
    Add-Type @"
using System; using System.Runtime.InteropServices;
public static class TestkitWindow {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
  }
  $Process.Refresh()
  $hwnd = $Process.MainWindowHandle
  if ($hwnd -eq [IntPtr]::Zero) { return }
  $rect = New-Object TestkitWindow+RECT
  [TestkitWindow]::GetClientRect($hwnd, [ref]$rect) | Out-Null
  $bmp = New-Object System.Drawing.Bitmap ([math]::Max(1, $rect.R - $rect.L)), ([math]::Max(1, $rect.B - $rect.T))
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  [TestkitWindow]::PrintWindow($hwnd, $hdc, 3) | Out-Null
  $g.ReleaseHdc($hdc); $g.Dispose()
  if ($Full) {
    $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    return
  }
  $small = New-Object System.Drawing.Bitmap $bmp, 640, ([int](640 * $bmp.Height / $bmp.Width))
  $small.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
  $small.Dispose(); $bmp.Dispose()
}

# The game started through its tools\run_scripted.ps1 (window shots on a timeline), muted (only the
# samples are zeroed: SDL and the sound driver run as usual), then its newest log copied to the run.
# -Build: the build folder's name after win-amd64- (release, or devkit for the developer kit's build).
# The graphics card is claimed for the run (gpu_claim.ps1): it waits while another program's claim is there.
function Invoke-Game([string]$Repo, [string]$Script, [string]$UserData, [string]$Run, [string]$Shots,
                     [string]$Extra = "", [int]$QuitTimeout = 180, [string]$Build = "release",
                     [switch]$ShotsFromLog, [string]$RenderDocCapture = "") {
  $claim = Enter-GpuClaim "$Repo $(Split-Path $Run -Leaf)"
  try {
    Invoke-GameRun @PSBoundParameters
  } finally {
    Exit-GpuClaim $claim
  }
}

function Invoke-GameRun([string]$Repo, [string]$Script, [string]$UserData, [string]$Run, [string]$Shots,
                        [string]$Extra = "", [int]$QuitTimeout = 180, [string]$Build = "release",
                        [switch]$ShotsFromLog, [string]$RenderDocCapture = "") {
  # The game of a run just before can still be closing (saving, its threads ending): up to 60 s for it
  # to go before calling it another run (2026-11-12: three runs of a chain were lost to this).
  for ($i = 0; $i -lt 120 -and (Get-Process *recompiled* -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 500 }
  if (Get-Process *recompiled* -ErrorAction SilentlyContinue) { throw "a game is already running" }
  # The portal menu's lists (recent, pinned, favourites) are in the data folder next to the user data
  # (<user data>\..\Skylanders\Figures), which every run shares: the owner's are put in before each run, so a menu
  # picture doesn't show what an earlier test placed (2026-11-21: Recent led with a figure a night's crash run had put
  # on). The owner's files are only read.
  $menuDir = Join-Path (Join-Path (Split-Path $UserData -Parent) "Skylanders") "Figures"
  if ((Test-Path $menuDir) -and $menuDir -ne (Join-Path $script:Skylanders "Figures")) {
    foreach ($list in "recent", "pinned", "favourites") {
      foreach ($player in 1, 2) {
        $name = "portal_menu_${list}_p$player.txt"
        $own = Join-Path (Join-Path $script:Skylanders "Figures") $name
        $copy = Join-Path $menuDir $name
        if (Test-Path $own) { Copy-Item $own $copy -Force } elseif (Test-Path $copy) { Remove-Item $copy -Force }
      }
      # Since the menu keeps them per game: portal_menu_<list>_p<player>_<Game>.txt.
      Get-ChildItem $menuDir -Filter "portal_menu_${list}_p*_*.txt" -File | Remove-Item -Force
      Get-ChildItem (Join-Path $script:Skylanders "Figures") -Filter "portal_menu_${list}_p*_*.txt" -File -ErrorAction SilentlyContinue |
        Copy-Item -Destination $menuDir -Force
    }
  }
  $repoDir = Get-RepoDir $Repo
  $logDir = Join-Path $repoDir "out\build\win-amd64-$Build\logs"
  $before = Get-Date
  # --discord_presence=false: a test run showed "playing with Chop Chop" on the owner's Discord (2026-12-04, he asked
  # why Spyro was running); before $Extra, so a run that tests the presence can still turn it on.
  # --language=english: pictures of a run end up in public polls and answers, and those are English (owner 2026-12-25);
  # without it the game takes the language of Windows. A run that is about German says so in $Extra, the last one wins.
  $gameArgs = "--user_data_root=$UserData --portal_mode=software --language=english --fullscreen=false --resolution=1920x1080 " +
          "--audio_mute=true --skip_intro=true --discord_presence=false --input_script=$Script $Extra"
  # RULES.md: a setting with an empty value can make the game drop its command line and run on the real data.
  if ($gameArgs -match '(^|\s)--\w+=(\s|$)') { throw "a setting with an empty value: $($Matches[0])" }
  # The shots run alongside the route; once they are done the game keeps going until the route's
  # quit, at most $QuitTimeout more seconds (then it is stopped and the verdict says NO QUIT).
  # SDL keeps the display on while a game runs (ES_DISPLAY_REQUIRED), which switches monitors back
  # on that were turned off for a night of test runs; the games inherit this hint.
  $env:SDL_VIDEO_ALLOW_SCREENSAVER = "1"
  # The game window never takes the keyboard from whoever uses the PC (2026-12-22: a test launcher did, and an Enter
  # typed elsewhere started a game). The routes steer a virtual controller and need no focus.
  $env:SDL_WINDOW_ACTIVATE_WHEN_SHOWN = "0"
  Push-Location $repoDir
  # The shared runner in the game's skylanders-portal; an older checkout still has its own copy.
  $runner = ".\thirdparty\skylanders-portal\tools\run_scripted.ps1"
  if (-not (Test-Path $runner)) { $runner = ".\tools\run_scripted.ps1" }
  # -ShotsFromLog: no timeline; each picture is taken a second after the game logs the route's
  # "log shot <name>" line, so a waitfor before it (any length) can't put it off (2026-11-12).
  # The runner splits its timeline at ";"; commas (as in a route's "# shots:" header) count the same, since a
  # comma list passed straight in made the runner throw "unknown step" and ended the run (2026-11-28).
  $timeline = if ($ShotsFromLog) { "" } else { $Shots -replace ',', ';' }
  # -RenderDocCapture <path\prefix>: the game started through RenderDoc (the runner's own option), so the dev kit's
  # "renderdoc <frames>" line can take a capture (the SDK only talks to a RenderDoc that is already loaded).
  $more = @{}
  if ($RenderDocCapture) { $more.RenderDocCapture = $RenderDocCapture }
  $exe = $script:Games[$Repo].Exe
  try { & $runner -OutDir $Run -GameArgs $gameArgs -Shots $timeline -Config $Build -KeepRunning @more 2>&1 | Out-File -Encoding utf8 (Join-Path $Run "run.txt") }
  catch {
    # The runner gave up (2026-11-26: "the game has no window" for a game that ran its other build's exe): the game
    # goes too, so it doesn't run on after this run's turn and claim on the graphics card are given back (the GPU watch
    # had to claim the card for it, 00:37).
    Get-Process "$exe*" -ErrorAction SilentlyContinue | Stop-Process -Force -Confirm:$false
    throw
  }
  finally { Pop-Location }
  $limit = 2 * $QuitTimeout
  if ($ShotsFromLog) { $limit += 2 * [int](Get-ScriptLength $Script) }
  $reader = $null
  try {
    for ($i = 0; $i -lt $limit -and (Get-Process $exe -ErrorAction SilentlyContinue); $i++) {
      Start-Sleep -Milliseconds 500
      if (-not $ShotsFromLog) { continue }
      if (-not $reader) {
        $file = Get-ChildItem $logDir -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $before } |
          Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if (-not $file) { continue }
        # Delete sharing too: the game renames its log when it rotates (5 MB, name.1.log, ...). Without it the rename
        # failed while this reader held the file, and spdlog truncated the log instead (2026-12-02: a 400-sample CPU
        # profile kept 37 samples, and the run's start with its Where lines was gone).
        $livePath = $file.FullName
        $stream = [IO.File]::Open($livePath, [IO.FileMode]::Open, [IO.FileAccess]::Read,
                                  [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
        $reader = New-Object IO.StreamReader($stream)
      } elseif ((Test-Path -LiteralPath $livePath) -and (Get-Item -LiteralPath $livePath).Length -lt $stream.Position) {
        # Rotated: this handle now reads the renamed part; the name holds the game's new file.
        $reader.Dispose()
        $stream = [IO.File]::Open($livePath, [IO.FileMode]::Open, [IO.FileAccess]::Read,
                                  [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
        $reader = New-Object IO.StreamReader($stream)
      }
      while ($null -ne ($line = $reader.ReadLine())) {
        # The game refused the whole route ("Input script: cannot parse '<line>'", then "cannot use '<route>'"): it only
        # sits at the title from here, so the run ends now instead of after the timeout (2026-12-18: "stacks 60" in
        # sc_load_profile held the card for 12 minutes of title screen). The verdict says NO QUIT, the log names the line.
        if ($line -match 'Input script: cannot use ') {
          Write-Warning "the game refused the route: $line"
          $i = $limit
          break
        }
        # Not the game's own "shot <name>" (its line names the file it wrote, "<name>.png").
        if ($line -match 'Input script: shot (\S+)( full)?' -and -not $Matches[1].EndsWith(".png")) {
          $name = $Matches[1]; $full = [bool]$Matches[2]
          Start-Sleep -Milliseconds 1000
          # The one with a window: a game started with its other build's disc runs that build's exe ("<exe>_...",
          # skylanders-portal sibling_build.h, 2026-11-26) and has none itself.
          $game = Get-Process "$exe*" -ErrorAction SilentlyContinue |
            Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero } | Select-Object -First 1
          if ($game) { Save-GameWindow $game (Join-Path $Run "$name.png") -Full:$full }
        }
      }
    }
  } finally {
    if ($reader) { $reader.Dispose() }
  }
  Get-Process "$exe*" -ErrorAction SilentlyContinue | Stop-Process -Force -Confirm:$false
  Start-Sleep -Milliseconds 500
  $log = Get-ChildItem $logDir -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $before } |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if (-not $log) { return $null }
  $copy = Join-Path $Run "game.log"
  # A long run rotates its log (name.log, then name.1.log, name.2.log, ... older and older): the copy joins the parts,
  # oldest first, so verdicts and RUN CHECK see the whole run (2026-12-02).
  $base = [IO.Path]::GetFileNameWithoutExtension($log.Name)
  # Only parts written during this run: the logs folder is the build's and keeps older runs' parts.
  $parts = @(Get-ChildItem $logDir -File -Filter "$base.*.log" -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match "^$([regex]::Escape($base))\.(\d+)\.log$" -and $_.LastWriteTime -gt $before } |
    Sort-Object { [int]($_.Name -replace '^.*\.(\d+)\.log$', '$1') } -Descending)
  if ($parts.Count) {
    $all = @($parts | ForEach-Object { $_.FullName }) + @($log.FullName)
    $out = [IO.File]::Create($copy)
    try {
      foreach ($p in $all) {
        $in = [IO.File]::Open($p, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
        try { $in.CopyTo($out) } finally { $in.Dispose() }
      }
    } finally { $out.Dispose() }
  } else {
    Copy-Item $log.FullName $copy
  }
  $copy
}

# One line per run: crash lines, whether the script reached its quit, the FPS samples' range, any
# expected log line (Get-RouteHeader's Expect) that never came and any rejected one (Reject) that
# did.
# The figure files the run wrote, read back (figure_check.py); "" when they are fine, else the lines for the verdict.
function Get-FigureTrouble([string]$Run) {
  $out = @(& python -I (Join-Path $PSScriptRoot "figure_check.py") (Join-Path $script:Skylanders "Figures") (Join-Path $Run "figures"))
  if ($LASTEXITCODE -eq 0) { return "" }
  if (-not $out.Count) { $out = @("figure_check.py: no answer") }
  $out -join "`n"
}

function Get-Verdict([string]$Repo, [string]$Log, [string[]]$Expect = @(), [string[]]$Reject = @()) {
  if (-not $Log) { return "${Repo}: NO LOG" }
  $lines = Get-Content $Log
  $trouble = @($lines | Select-String $script:TroublePattern)
  $quit = @($lines | Select-String "Input script: quit").Count
  $missing = @($Expect | Where-Object { -not ($lines | Select-String -Pattern ([regex]::Escape($_) -replace '\\\*', '\S*') -Quiet) })
  $rejected = @($Reject | Where-Object { $lines | Select-String -SimpleMatch $_ -Quiet })
  $fps = @($lines | Select-String "guest FPS" | ForEach-Object { [double]($_.Line -replace '^.*Input script: ([\d.]+) guest FPS.*$', '$1') })
  $range = if ($fps.Count) { "fps {0:N0}-{1:N0}" -f ($fps | Measure-Object -Minimum).Minimum, ($fps | Measure-Object -Maximum).Maximum } else { "no fps samples" }
  $state = if ($trouble.Count) { "TROUBLE" } elseif ($rejected.Count) { "REJECTED" } elseif ($missing.Count) { "MISSING" } elseif ($quit) { "ok" } else { "NO QUIT" }
  $text = "{0}: {1} ({2} log lines, {3} trouble lines, {4})" -f $Repo, $state, $lines.Count, $trouble.Count, $range
  foreach ($t in $trouble | Select-Object -First 3) { $text += "`n    " + $t.Line.Substring(0, [Math]::Min(200, $t.Line.Length)) }
  foreach ($r in $rejected) { $text += "`n    in the log, but must not be: $r" }
  foreach ($m in $missing) { $text += "`n    never in the log: $m" }
  $text
}

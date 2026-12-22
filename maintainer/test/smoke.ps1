# smoke.ps1 -Repo <Repo> -Route <name in routes\ or a file> [-Then <route>] [-Shots "..."] [-Save]
#           [-Extra "<game args>"] [-Build devkit] [-Again]
# One scripted run of the built game (out\build\win-amd64-release) on its own user data: the route's
# "# save:" line (or -Save) copies the real saves first. -Then appends a second route in place of the
# first one's quit (e.g. -Then menus, or several: -Then menus+menu_options). Window shots: -Shots, else the route's "log shot <name>" marks,
# else its "# shots:" line. Prints one verdict line, counting the "# expect:" log lines too; the run
# (shots, log, the expanded route) stays in %LOCALAPPDATA%\SkylandersDev\runs\smoke\<Repo>.
# A save route also has its written figure files read back. -Again starts on the save and the figures the run before
# left, so reaching the level proves that what the game wrote loads again.
param([Parameter(Mandatory = $true)][string]$Repo, [Parameter(Mandatory = $true)][string]$Route,
      [string]$Then = "", [string]$Shots = "", [switch]$Save, [string]$Extra = "", [string]$Build = "release", [switch]$Again)
. (Join-Path $PSScriptRoot "testkit.ps1")
$head = Get-RouteHeader $Route $Then
$t = New-TestRun $Repo "smoke" $Repo -Save:($Save -or $head.Save) -Again:$Again
$script = Expand-Route $Route $t.Run $Then -KeepFigures:$Again
Assert-RouteFigures $script
if (-not $Shots) { $Shots = Get-ScriptShots $script }
if (-not $Shots) { $Shots = $head.Shots }
$log = Invoke-Game $Repo $script $t.UserData $t.Run $Shots $Extra -Build $Build
$verdict = Get-Verdict $Repo $log $head.Expect $head.Reject
$figures = if ($Save -or $head.Save) { Get-FigureTrouble $t.Run } else { "" }
# "FIGURES" in place of "ok": a run that reached everything and left a broken figure file isn't a good one.
if ($figures) { $verdict = ($verdict -replace "^${Repo}: ok ", "${Repo}: FIGURES ") + "`n    $figures" }
$verdict

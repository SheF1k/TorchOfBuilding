# Checks, in Release (10-16x faster than Debug: the Crafter self-check 8 s instead of 126 s).
#   tools\check.ps1                 quick: function sizes, engine + tests (pinned build DPS included);
#                                   -Tests "<regex>" runs only those (each test in its own process, by name)
#                                   (Release in build\msvc, the app's tree; Debug in build\engine, with Qt off)
#   tools\check.ps1 -Full           once per merge into main: also the Debug test suite, the app (Release) and the Crafter
#                                   self-check, and lowers tools\function_budget.txt where a listed function shrank
# Run from anywhere; it sets up the MSVC environment itself (once, cached in build\vcvars-env.json) and configures the
# build folders of a new worktree. Steps that do not wait for each other run at the same time (Together), all of it
# below normal priority, so the machine stays usable meanwhile.
param([switch]$Full, [string]$Tests = "")

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
# An object that took longer than this to compile gets a WARN line; it does not fail the check (owner, 2026-11-09).
$slowCompileSecs = 30
$started = Get-Date
$failed = @()
[Diagnostics.Process]::GetCurrentProcess().PriorityClass = "BelowNormal"   # everything started from here takes it too

# The MSVC environment, set in this process once instead of running vcvars64.bat (~1.1 s) in every step. What vcvars
# changes is kept in build\vcvars-env.json (PATH as the part it puts in front) and read again while its cl.exe exists;
# a Visual Studio update moves cl.exe, and the file is made afresh.
function Import-VcvarsEnv {
    $cache = Join-Path $root "build\vcvars-env.json"
    $saved = $null
    if (Test-Path $cache) {
        try { $saved = Get-Content $cache -Raw | ConvertFrom-Json } catch { $saved = $null }
        if ($saved -and -not (Test-Path $saved.cl)) { $saved = $null }
    }
    if (-not $saved) {
        $marker = "===TOB-VCVARS==="
        $lines = cmd /c "set && echo $marker && `"$vcvars`" >nul 2>nul & set"
        $before = @{}; $after = @{}; $into = $before
        foreach ($line in $lines) {
            if ($line.Trim() -eq $marker) { $into = $after; continue }
            $i = $line.IndexOf("=")
            if ($i -gt 0) { $into[$line.Substring(0, $i)] = $line.Substring($i + 1) }
        }
        $vars = [ordered]@{}; $pathPrefix = ""
        foreach ($k in $after.Keys) {
            if ($k -ieq "Path") {
                $old = $before[$k]
                $pathPrefix = if ($old -and $after[$k].EndsWith($old)) { $after[$k].Substring(0, $after[$k].Length - $old.Length) } else { $after[$k] + ";" }
            }
            elseif ($before[$k] -ne $after[$k]) { $vars[$k] = $after[$k] }
        }
        $cl = $null
        foreach ($dir in $pathPrefix.Split(";")) { if ($dir -and (Test-Path (Join-Path $dir "cl.exe"))) { $cl = Join-Path $dir "cl.exe"; break } }
        if (-not $cl) { throw "vcvars64.bat set up no cl.exe ($vcvars)" }
        $saved = [pscustomobject]@{ cl = $cl; pathPrefix = $pathPrefix; vars = [pscustomobject]$vars }
        New-Item -ItemType Directory -Force (Split-Path $cache) | Out-Null
        $saved | ConvertTo-Json -Depth 3 | Set-Content $cache -Encoding utf8
    }
    foreach ($p in $saved.vars.PSObject.Properties) { Set-Item -Path "env:$($p.Name)" -Value $p.Value }
    $env:Path = $saved.pathPrefix + $env:Path
}
Import-VcvarsEnv

# A failed step's lines that say what went wrong; for a failed test, its name and what it expected (Catch2 prints the
# name between two rules and the values after "FAILED:").
function FailureLines([string[]]$out) {
    $rule = '^-{60,}\s*$'
    $show = New-Object Collections.Generic.List[string]
    $name = ""; $after = 0
    for ($i = 0; $i -lt $out.Count; $i++) {
        $line = $out[$i]
        if ($line -match $rule) {
            if ($i + 1 -lt $out.Count -and $out[$i + 1] -match '\S' -and $out[$i + 1] -notmatch '^\S:?[^ ]*\(\d+\)$') { $name = $out[$i + 1] }
            $after = 0
        }
        elseif ($line -cmatch 'FAILED:\s*$') { if ($name) { $show.Add("test: $name"); $name = "" }; $show.Add($line); $after = 6 }
        elseif ($after -gt 0) { if ($line -match '\S') { $show.Add($line) }; $after-- }
        elseif ($line -match 'error|FAILED|Failed|CHANGED|FAIL ') { $show.Add($line) }
    }
    $show | Select-Object -First 40
}

# Runs steps at the same time and reports each as it ends. A step: @{ name; command; needs (a step before that must have
# passed); show (print its output); env (variables for it alone) }.
function Together([hashtable[]]$steps) {
    $running = @()
    foreach ($s in $steps) {
        # A step whose build failed would check the old program: skip it.
        if ($s.needs -and $script:failed -contains $s.needs) {
            Write-Host ("skip  {0} ({1} failed)" -f $s.name, $s.needs); $script:failed += $s.name; continue
        }
        $info = New-Object Diagnostics.ProcessStartInfo "cmd.exe", "/d /s /c `"$($s.command) 2>&1`""
        $info.WorkingDirectory = $root
        $info.UseShellExecute = $false
        $info.CreateNoWindow = $true
        $info.RedirectStandardOutput = $true
        if ($s.env) { foreach ($k in $s.env.Keys) { $info.EnvironmentVariables[$k] = $s.env[$k] } }
        $p = [Diagnostics.Process]::Start($info)
        $running += [pscustomobject]@{ step = $s; process = $p; text = $p.StandardOutput.ReadToEndAsync(); since = Get-Date }
    }
    while ($running) {
        foreach ($r in @($running | Where-Object { $_.process.HasExited })) {
            $secs = [int]((Get-Date) - $r.since).TotalSeconds
            $out = @($r.text.Result -split "\r?\n" | Where-Object { $_ -ne "" })
            if ($r.process.ExitCode -eq 0) {
                Write-Host ("ok    {0} ({1} s)" -f $r.step.name, $secs)
                if ($r.step.show) { $out | ForEach-Object { Write-Host "      $_" } }
            }
            else {
                Write-Host ("FAIL  {0} ({1} s)" -f $r.step.name, $secs)
                FailureLines $out | ForEach-Object { Write-Host "      $_" }
                $script:failed += $r.step.name
            }
            $running = @($running | Where-Object { $_ -ne $r })
        }
        if ($running) { Start-Sleep -Milliseconds 50 }
    }
}

# A build folder that was never configured (a new worktree) is configured first.
function Configure([string[]]$presets) {
    $new = @($presets | Where-Object { -not (Test-Path (Join-Path $root $(if ($_ -eq "msvc") { "build\msvc\CMakeCache.txt" } else { "build\engine\CMakeCache.txt" }))) })
    if ($new) { Together @($new | ForEach-Object { @{ name = "configure $_"; command = "cmake --preset $_" } }) }
}

# Objects that took over $slowCompileSecs to compile, from a build tree's Ninja log (the latest entry per object). MSVC's
# optimizer is superlinear in a function's size, so a function that grows too big shows up here first (calculateOnce
# once took 207 s; see "Compile time" in CLAUDE.md).
function SlowObjects([string]$tree) {
    $log = Join-Path $root "$tree\.ninja_log"
    if (-not (Test-Path $log)) { return }
    $latest = @{}
    foreach ($line in [IO.File]::ReadAllLines($log)) {
        $f = $line.Split("`t")
        if ($f.Count -ge 4 -and $f[3].EndsWith(".obj")) { $latest[$f[3]] = ([int64]$f[1] - [int64]$f[0]) / 1000.0 }
    }
    foreach ($obj in ($latest.Keys | Sort-Object)) {
        $secs = $latest[$obj]
        $path = if ([IO.Path]::IsPathRooted($obj)) { $obj } else { Join-Path $root "$tree\$obj" }
        if ($secs -le $slowCompileSecs -or -not (Test-Path $path)) { continue }   # quick enough, or a source since removed
        # engine/CMakeFiles/tob_engine.dir/Release/src/SkillDps.cpp.obj -> engine/src/SkillDps.cpp (Release)
        $name = $obj
        if ($obj -match '^(.*?)/?CMakeFiles/[^/]+\.dir/([^/]+)/(.+)\.obj$') { $name = ("{0}/{1} ({2})" -f $matches[1], $matches[3], $matches[2]).TrimStart('/') }
        Write-Host ("WARN  {0} took {1:N0} s to compile (over {2} s)" -f $name, $secs, $slowCompileSecs)
    }
}

# Release builds in the app's tree (build\msvc; for the quick check only the engine, tests and tob_coverage), so an
# engine change is compiled once for the checks and the app alike (2026-12-07: the engine-only tree compiled it a second
# time). -Full builds the whole app once: tob_app_linkcheck links TorchOfBuilding.exe's objects to another file, so the
# exe itself is left alone (the owner may have it open; its link would fail) and rebuilding it afterwards is a link.
if ($Full) { Configure "msvc", "engine-only" } else { Configure "msvc" }
$build = if ($Full) { "Release build (engine, tests, app, Crafter)" } else { "engine build (Release)" }
$preset = if ($Full) { "check-full" } else { "check-release" }
# Functions over 400 lines may not grow, and no other may cross 400 (tools\function_budget.txt).
$budget = if ($Full) { " --tighten" } else { "" }
Together @{ name = "function sizes"; command = "python tools\function_sizes.py$budget"; show = $true },
         @{ name = $build; command = "cmake --build --preset $preset" }
SlowObjects "build\msvc"
# All tests in a few processes, or the ones named, each in its own (tests/CMakeLists.txt, TOB_TEST_SHARDS).
$ctest = if ($Tests) { "ctest --preset msvc-release-single --no-tests=error -R `"$Tests`"" } else { "ctest --preset msvc-release" }
Together @{ name = "tests (Release) $Tests".Trim(); command = $ctest; needs = $build }

if ($Full) {
    # The game pictures (data\icons) are kept out of git, so a git worktree has none: the self-check then reads the main
    # checkout's (TOB_ICON_DIR; owner, 2026-11-09), nothing copied or linked, and still checks this tree's JSON and builds.
    $icons = ""
    if (-not (Test-Path (Join-Path $root "data\icons\talents"))) {
        try { $common = git -C $root rev-parse --path-format=absolute --git-common-dir 2>$null } catch { $common = $null }
        $icons = if ($common) { Join-Path (Split-Path -Parent $common) "data\icons" } else { "" }
        if (-not $icons -or -not (Test-Path (Join-Path $icons "talents"))) {
            $icons = ""
            Write-Host "note  no game pictures (data\icons): the Crafter self-check skips its picture checks"
        }
    }
    $qt = @{ QT_QPA_PLATFORM = "offscreen"; QT_PLUGIN_PATH = "C:\Qt\6.8.0\msvc2022_64\plugins"; TOB_ICON_DIR = $icons
             PATH = "C:\Qt\6.8.0\msvc2022_64\bin;$env:PATH" }
    # The Crafter self-check's areas (app\craft_selftest.h) in processes of about the same length; the last one takes every
    # area the others do not name, so a new area is never left out.
    $selftest = "build\msvc\app\Release\tob_craft_selftest.exe data"
    $groups = @("mods"), @("moremods", "hero"), @("gear", "skills"), @("builds", "talents", "undo")
    $crafter = @($groups | ForEach-Object { @{ name = "Crafter self-check: $($_ -join ', ')"; command = "$selftest $($_ -join ' ')"; needs = $build; env = $qt } })
    $crafter += @{ name = "Crafter self-check: the other areas"; command = "$selftest --but $(($groups | ForEach-Object { $_ }) -join ' ')"; needs = $build; env = $qt }
    # Debug stays in the engine-only tree (Qt off): every -Full also proves the engine builds without Qt.
    Together (@(@{ name = "Debug build (no Qt) and tests"; command = "cmake --build --preset engine-debug && ctest --preset engine-debug" }) + $crafter)
}

$total = [int]((Get-Date) - $started).TotalSeconds
if ($failed.Count -eq 0) { Write-Host "all passed ($total s)"; exit 0 }
Write-Host ("{0} failed: {1} ({2} s)" -f $failed.Count, ($failed -join ", "), $total)
exit 1

# Dot-sourced by the check scripts, which set $root (the checkout) first.
$vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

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

# From Mother3Port: ./tests/hd2d/sweep.ps1 -Build build-win/verified/player -Maps 1,14,21
# -BattleGroups (1..64) checks the loaded group. A matching ID alone does not prove a visible enemy.
# Requires the private fixture in build-win/probes and local rom.cfg / bios.cfg.
# -SyntheticOnly selects only maps without doors. It tests the live renderer
# at the approximate map center, not a scripted entrance or walkable spawn.
param(
    [string]$Build,
    [string]$Out,
    [string[]]$Maps,
    [ValidateRange(1, 1000000)][int]$Frames = 110,
    [ValidateRange(1, 32)][int]$Jobs = 2,
    [switch]$SyntheticOnly,
    [ValidateRange(1, 64)][int[]]$BattleGroups
)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$local = Join-Path $root 'build-win'
if (!$Build) { $Build = $local }
$Build = (Resolve-Path -LiteralPath $Build).ProviderPath
if (!$Out) { $Out = Join-Path $local ("sweeps/" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')) }
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
if (Test-Path -LiteralPath $Out) { throw "Use a new sweep output directory. Already exists: $Out" }

function Get-SweepFile([string]$Path) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Missing sweep input: $Path" }
    return (Resolve-Path -LiteralPath $Path).ProviderPath
}
function Get-SweepMedia([string]$Name) {
    $cfg = Join-Path $Build "$Name.cfg"
    if (!(Test-Path -LiteralPath $cfg)) { $cfg = Join-Path $local "$Name.cfg" }
    $path = (Get-Content -LiteralPath (Get-SweepFile $cfg) -TotalCount 1 -Encoding UTF8).Trim().Trim('"')
    if (![IO.Path]::IsPathRooted($path)) { $path = Join-Path (Split-Path $cfg) $path }
    return Get-SweepFile $path
}
$binary = Get-SweepFile "$Build/Mother3Recomp.exe"
$config = Join-Path $Build 'game.toml'
if (!(Test-Path -LiteralPath $config)) { $config = Get-SweepFile "$root/game.toml" }
$rom = Get-SweepMedia 'rom'
$bios = Get-SweepMedia 'bios'
$state = Get-SweepFile "$local/probes/away.state"
if ($BattleGroups -and ($Maps -or $SyntheticOnly)) { throw 'Choose battle groups or maps, not both.' }
$items = if ($BattleGroups) { $BattleGroups | ForEach-Object { "$_" } } elseif ($Maps) { $Maps -split ',' } else { Get-Content -LiteralPath "$PSScriptRoot/maps.txt" }
$ids = foreach ($item in $items) {
    if ($item.Trim() -notmatch '^[0-9]{1,3}$') { throw "Invalid map number: $item" }
    [int]$item
}
$ids = @($ids | Select-Object -Unique)
if (!$ids.Count) { throw 'No maps selected.' }

# Isolate both executable-relative and working-directory-relative writes.
New-Item -ItemType Directory -Path $Out | Out-Null
# Trigger a single step from away.state (frame 14855). Longer input walks
# straight through a second door before the capture on many maps.
$inputFile = Join-Path $Out 'step.input'
Set-Content -LiteralPath $inputFile -Encoding ASCII -Value @(
    '# gbarecomp-keyinput-v1', '0,0x03FF', '14860,0x03EF', '14864,0x03FF'
)
$player = New-Item -ItemType Directory -Path "$Out/player"
$exe = Join-Path $player.FullName 'Mother3Recomp.exe'
Copy-Item -LiteralPath $binary -Destination $exe
Set-Content -LiteralPath "$player/config.ini" -Encoding ASCII -Value @(
    '[Launcher]', 'm3_hd2d = 1', 'm3_live_title = 0'
)
Write-Host "Sweep output: $Out"
# Match m3_devwarp.cpp. No entrance leaves the player on the original map,
# so a screenshot in that case would mislabel the cabin as the target.
$entrances = @{}
$placements = @{}
$cart = [IO.File]::OpenRead($rom)
try {
    $cart.Position = 0x1169C28
    $table = [byte[]]::new(8 * 0x5dc)
    if ($cart.Read($table, 0, $table.Length) -ne $table.Length) { throw 'Missing entrance table.' }
    for ($offset = 4; $offset -lt $table.Length; $offset += 8) {
        $entrances[[int][BitConverter]::ToUInt16($table, $offset)] = $true
    }
    if ($SyntheticOnly) {
        $ids = @($ids | Where-Object { !$entrances.ContainsKey($_) })
        if (!$ids.Count) { throw 'No maps without an entrance in the selection.' }
        # Match Cartridge::field in src/hd2d/rom.hpp. Each size unit is
        # 16 cells of 16 pixels. A looping floor may be smaller than the
        # scenery above it. Check that layer's unpacked size before using it.
        $reader = [IO.BinaryReader]::new($cart)
        $layers = 0xf9003c
        $cart.Position = $layers
        $count = $reader.ReadUInt32()
        foreach ($id in $ids) {
            $header = 0xd2e1e4 + 28 * $id
            $cart.Position = $header + 24
            $floor = $reader.ReadByte()
            $x = 128 * (1 + ($floor -band 7))
            $y = 128 * (1 + (($floor -shr 3) -band 7))
            $middle = 3 * $id + 1
            if ($middle -lt $count) {
                $cart.Position = $layers + 4 * ($middle + 1)
                $offset = $reader.ReadUInt32()
                if ($offset) {
                    $cart.Position = $header + 20
                    $control = $reader.ReadByte()
                    $cols = 16 * (1 + ($control -band 7))
                    $rows = 16 * (1 + (($control -shr 3) -band 7))
                    $cart.Position = $layers + $offset
                    $packed = $reader.ReadUInt32()
                    if (($packed -band 255) -eq 16 -and ($packed -shr 8) -eq (2 * $cols * $rows)) {
                        $x = [Math]::Max($x, 8 * $cols)
                        $y = [Math]::Max($y, 8 * $rows)
                    }
                }
            }
            # The paper map and towers use custom origins. A center
            # placement lands halfway up the unpainted pan on 236 and 237.
            if ($id -eq 219) { $x = 120; $y = 80 }
            if ($id -in 236,237) { $x = 120; $y = 375 }
            $placements[$id] = "${id}:${x}:$y"
        }
        Write-Host "Synthetic map centers: $($ids.Count)"
    }
} finally { $cart.Dispose() }
# Capture the amusement park before its scripted exit and two slow
# entrances after the fade. An explicit -Frames always wins.
$timing = @{}
if (!$PSBoundParameters.ContainsKey('Frames')) {
    if ($BattleGroups) { $Frames = 660 }  # let the opening text and enemies appear
    elseif ($SyntheticOnly) { $timing = @{ 67 = 430; 203 = 430; 219 = 430; 226 = 430; 232 = 430; 711 = 430 } }
    else { $timing = @{ 256 = 38; 83 = 450; 662 = 300 } }
}
$active = @{}
$failed = @()
try {
    $next = 0
    while ($next -lt $ids.Count -or $active.Count) {
        while ($next -lt $ids.Count -and $active.Count -lt $Jobs) {
            $id = $ids[$next++]
            if (!$BattleGroups -and !$SyntheticOnly -and !$entrances.ContainsKey($id)) {
                Add-Content -LiteralPath "$Out/summary.txt" -Encoding UTF8 -Value "requested=$id reached=none status=no-entrance"
                continue
            }
            $work = (New-Item -ItemType Directory -Path "$Out/$id").FullName
            $start = [Diagnostics.ProcessStartInfo]::new()
            $start.FileName = $exe
            $start.WorkingDirectory = $work
            $start.UseShellExecute = $false
            $start.CreateNoWindow = $true
            $start.WindowStyle = 'Hidden'
            $start.RedirectStandardOutput = $true
            $start.RedirectStandardError = $true
            $duration = if ($timing.ContainsKey($id)) { $timing[$id] } else { $Frames }
            $start.Arguments = '--no-launcher --no-window --config "{0}" --rom "{1}" --bios "{2}" --save-path "{3}/private.sav" --state-dir "{3}" --load-state "{4}" --frames {5} --dump-png "{6}/{7}.png"' -f $config,$rom,$bios,$work,$state,$duration,$Out,$id
            # Only the child gets these values. Ignore inherited record/watch paths.
            $vars = $start.EnvironmentVariables
            foreach ($key in @($vars.Keys)) {
                if ($key -match '^(M3_|GBARECOMP_)') { $vars.Remove($key) }
            }
            $vars['PATH'] = "$Build;C:\msys64\mingw64\bin;$env:PATH"
            $vars['SDL_AUDIODRIVER'] = 'dummy'
            $vars['GBARECOMP_DIAGNOSTICS'] = '0'
            $vars['GBARECOMP_SESSION_DIAGNOSTICS'] = '0'
            $vars['GBARECOMP_INPUT_REPLAY'] = $inputFile
            $vars['M3_HD2D_TRACE'] = '1'
            $vars['M3_HD2D_SYNC'] = '1'
            # Draw every frame, as play does: the picture tells the game how far people are seen.
            $vars['M3_HD2D_WATCH'] = "$work,100000"
            if ($BattleGroups) { $vars['M3_FIGHT'] = "$id" }
            else { $vars['M3_WARP'] = if ($SyntheticOnly) { $placements[$id] } else { "$id" } }
            $process = [Diagnostics.Process]::Start($start)
            $active[$id] = @{
                Process = $process
                Output = $process.StandardOutput.ReadToEndAsync()
                Error = $process.StandardError.ReadToEndAsync()
            }
        }
        foreach ($id in @($active.Keys)) {
            $job = $active[$id]
            if (!$job.Process.HasExited) { continue }
            $errors = $job.Error.GetAwaiter().GetResult()
            [IO.File]::WriteAllText("$Out/$id.err", $errors)
            [IO.File]::WriteAllText("$Out/$id.out", $job.Output.GetAwaiter().GetResult())
            $exitCode = $job.Process.ExitCode
            $job.Process.Dispose()
            $active.Remove($id)
            $traces = [regex]::Matches($errors, '(?m)^\[mother3:hd2d\] frame=\d+ (?:map=(\d+) [^\r\n]*|battle )view=[^\r\n]+')
            $reached = 'unknown'
            $line = ''
            if ($traces.Count) {
                $line = $traces[$traces.Count - 1].Value
                if ($traces[$traces.Count - 1].Groups[1].Success) {
                    $reached = $traces[$traces.Count - 1].Groups[1].Value
                } else { $reached = 'battle' }
            }
            $png = [IO.FileInfo]::new("$Out/$id.png")
            if ($exitCode -ne 0 -or !$traces.Count -or !$png.Exists -or !$png.Length) {
                $failed += $id
                $status = 'failed'
            } elseif ($BattleGroups -and $reached -eq 'battle') {
                if ($line -match '\bgroup=(\d+)\b') {
                    $status = if ([int]$Matches[1] -eq $id) { 'battle' } else { 'redirected' }
                } else { $status = 'unverified' }  # older builds do not report the group
            } elseif ($BattleGroups -or $reached -ne "$id") { $status = 'redirected' }
            else { $status = 'matched' }
            $coverage = if ($BattleGroups) { 'fight' } elseif ($SyntheticOnly) { "synthetic warp=$($placements[$id])" } else { 'door' }
            Add-Content -LiteralPath "$Out/summary.txt" -Encoding UTF8 -Value "requested=$id reached=$reached status=$status exit=$exitCode coverage=$coverage $line"
        }
        if ($active.Count -ge $Jobs -or $next -ge $ids.Count) { Start-Sleep -Milliseconds 50 }
    }
} finally {
    foreach ($job in $active.Values) {
        if (!$job.Process.HasExited) { $job.Process.Kill() }
        $job.Process.Dispose()
    }
}
if ($failed.Count) { throw "Failed maps: $($failed -join ', '). See $Out/summary.txt and .err logs." }

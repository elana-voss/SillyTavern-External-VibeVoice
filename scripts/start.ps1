# start.ps1 - run by start.bat: asks for the model at the first start
# (remembered in settings.txt); at a later start it names the model and for
# 5 seconds the other model's number (1 or 2) switches to it and saves that
# (where settings.txt cannot be saved, for this start only; no wait with -DownloadOnly or redirected input or output). Then it downloads what that model needs
# (models.txt lists it) into models\ with curl.exe: each file to <file>.part, resumed where it stopped
# (-C -), renamed when complete, with a bar showing percent and time left.
# HF_TOKEN, when set, is sent as "Authorization: Bearer"; HF_ENDPOINT
# replaces https://huggingface.co (a mirror). Then it starts the server with
# that model and the other arguments (--port N); -DownloadOnly stops after
# the downloads (exit code 0 when all is there). models.txt and settings.txt
# are read and settings.txt rewritten by the server's --downloads mode; this
# script writes settings.txt only at the first start. Paths are taken
# literally (a folder may hold [ ]).
param([switch]$DownloadOnly, [Parameter(ValueFromRemainingArguments = $true)][string[]]$ServerArgs)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
Set-Location -LiteralPath $root

$server = Join-Path $root 'bin\st-vibevoice-server.exe'

# The server's --downloads lines (its head says which): models.txt and
# settings.txt are read there; on a fault its one line and exit.
function Get-Lines([string[]]$more) {
    $out = @(& $server --downloads @more)
    if ($LASTEXITCODE -ne 0) { $out | ForEach-Object { Write-Host $_ }; exit 1 }
    return , @($out | ForEach-Object { , @($_ -split ' ') })
}

# ---------- the model ----------
$settings = Join-Path $root 'settings.txt'
$asked = $false
if (-not (Test-Path -LiteralPath $settings)) {
    $gb = @{}
    foreach ($f in (Get-Lines @())) { if ($f[0] -eq 'size') { $gb[$f[1]] = $f[2] } }
    Write-Host 'Which VibeVoice model?'
    Write-Host "  1) 1.5B: better voice, takes any WAV as a voice ($($gb['1.5B']) GB download, about 4 GB of graphics memory)"
    Write-Host "  2) 0.5B: faster, two built-in voices only ($($gb['0.5B']) GB download, about 2 GB of graphics memory)"
    $answer = Read-Host 'Choose 1 or 2 [1]'
    $choice = if ($answer.Trim() -eq '2') { '0.5B' } else { '1.5B' }
    Set-Content -LiteralPath $settings -Value "model=$choice" -Encoding ASCII
    Write-Host 'Saved in settings.txt. To change it later, press its number while the server starts.'
    $asked = $true
}
$lines = Get-Lines @()

function Get-Have([string]$path) {
    # opened, a symbolic link counts by its target (Get-Item's Length is 0 for a link)
    if (-not (Test-Path -LiteralPath $path)) { return -1 }
    $f = [System.IO.File]::OpenRead($path)
    $have = $f.Length
    $f.Close()
    return $have
}

# ---------- the other model: its number within 5 seconds switches ----------
# Only in a console of its own: start.bat run by a check or with redirected
# input never waits (KeyAvailable throws there).
if (-not $asked -and -not $DownloadOnly -and -not [Console]::IsInputRedirected -and -not [Console]::IsOutputRedirected) {
    $model = ($lines | Where-Object { $_[0] -eq 'model' })[1]
    $o = $lines | Where-Object { $_[0] -eq 'other' }
    $other = $o[1]; $key = $o[2]
    $size = if ($o.Count -gt 3) { " ($($o[3]) GB download)" } else { '' }
    while ([Console]::KeyAvailable) { $null = [Console]::ReadKey($true) }  # keys pressed before the question
    Write-Host "Loading $model. Press $key within 5 seconds to use $other instead$size."
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($clock.Elapsed.TotalSeconds -lt 5) {
        if (-not [Console]::KeyAvailable) { Start-Sleep -Milliseconds 50; continue }
        if ([string][Console]::ReadKey($true).KeyChar -eq $key) {  # any other key is ignored
            $lines = Get-Lines @('--model', $other, '--save')
            if (($lines | Where-Object { $_[0] -eq 'saved' })[1] -eq 'yes') { Write-Host "Saved in settings.txt: $other from now on." }
            else { Write-Host "Could not save settings.txt (read-only?): $other only this time." }
            break
        }
    }
}
$model = ($lines | Where-Object { $_[0] -eq 'model' })[1]
$files = @($lines | Where-Object { $_[0] -eq 'file' } | ForEach-Object { , @($_[1], $_[2], [long]$_[3]) })

function Format-Size([double]$b) {
    if ($b -ge 1GB) { return '{0:N2} GB' -f ($b / 1GB) }
    return '{0:N1} MB' -f ($b / 1MB)
}

function Format-Time([double]$s) {
    $n = [long][Math]::Round($s)
    if ($n -ge 3600) { return '{0}:{1:D2}:{2:D2}' -f [long][Math]::Floor($n / 3600), [long][Math]::Floor(($n % 3600) / 60), ($n % 60) }
    return '{0}:{1:D2}' -f [long][Math]::Floor($n / 60), ($n % 60)
}

function Show-Bar([string]$name, [long]$have, [long]$size, [double]$rate) {
    $frac = [Math]::Min(1.0, $have / [double]$size)
    $width = 30
    $done = [int][Math]::Floor($frac * $width)
    $bar = ('#' * $done) + ('-' * ($width - $done))
    $left = if ($have -ge $size) { 'done' } elseif ($rate -gt 0) { (Format-Time (($size - $have) / $rate)) + ' left' } else { '--:-- left' }
    $text = '{0} [{1}] {2,3:N0}%  {3} / {4}  {5}' -f $name, $bar, ($frac * 100), (Format-Size $have), (Format-Size $size), $left
    # padded to the longest line drawn for this file, so a shorter one leaves no letters behind
    $script:barWidth = [Math]::Max($script:barWidth, $text.Length)
    Write-Host -NoNewline ("`r" + $text.PadRight($script:barWidth))
}

function Get-Download([string]$url, [string]$name, [long]$size) {
    $script:barWidth = 0
    $dest = Join-Path $root "models\$name"
    $have = Get-Have $dest
    if ($have -ge 0) {
        if ($have -eq $size) { return $true }
        Write-Host "models\$name has the wrong size; delete it and start again."
        return $false
    }
    $part = "$dest.part"
    if ((Test-Path -LiteralPath $part) -and (Get-Item -LiteralPath $part).Length -gt $size) { Remove-Item -LiteralPath $part }
    $start = if (Test-Path -LiteralPath $part) { (Get-Item -LiteralPath $part).Length } else { 0 }
    if ($start -eq $size) {  # complete, stopped before the rename
        Move-Item -LiteralPath $part $dest
        return $true
    }
    $out = Join-Path $root 'models\curl-out.txt'
    $err = Join-Path $root 'models\curl-err.txt'
    $cmd = "-sS -L --fail -C - -w %{http_code} -o `"$part`""
    if ($env:HF_TOKEN) { $cmd += " -H `"Authorization: Bearer $($env:HF_TOKEN)`"" }
    $cmd += " `"$url`""
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $p = Start-Process -FilePath 'curl.exe' -ArgumentList $cmd -NoNewWindow -PassThru `
        -WorkingDirectory $root -RedirectStandardOutput $out -RedirectStandardError $err
    $null = $p.Handle  # keeps the handle so ExitCode is readable after the exit
    while (-not $p.HasExited) {
        $have = if (Test-Path -LiteralPath $part) { (Get-Item -LiteralPath $part).Length } else { $start }
        $secs = $clock.Elapsed.TotalSeconds
        $rate = if ($secs -gt 1) { ($have - $start) / $secs } else { 0 }
        Show-Bar $name $have $size $rate
        Start-Sleep -Milliseconds 500
    }
    $p.WaitForExit()
    $have = if (Test-Path -LiteralPath $part) { (Get-Item -LiteralPath $part).Length } else { 0 }
    Show-Bar $name $have $size 0
    Write-Host ''
    $code = (Get-Content -LiteralPath $out -Raw -ErrorAction SilentlyContinue)
    $why = (Get-Content -LiteralPath $err -Raw -ErrorAction SilentlyContinue)
    Remove-Item -LiteralPath $out, $err -ErrorAction SilentlyContinue
    if ($p.ExitCode -eq 0 -and $have -eq $size) {
        Move-Item -LiteralPath $part $dest
        return $true
    }
    if ($code -match '429') {
        Write-Host 'Hugging Face answered 429 Too Many Requests: it counts downloads without login per'
        Write-Host 'address and 5 minutes. Wait a few minutes, or set HF_TOKEN (see README), then start again.'
    } elseif ($code -match '401|403') {
        Write-Host "Hugging Face refused the download ($code): check HF_TOKEN (see README)."
    } else {
        Write-Host "Download of $name stopped (curl exit $($p.ExitCode), HTTP $code): $why"
        Write-Host 'Start again to resume it.'
    }
    return $false
}

if (-not (Get-Command curl.exe -ErrorAction SilentlyContinue)) {
    Write-Host 'curl.exe is missing (Windows 10 1803 and later have it). See README for a manual download.'
    exit 1
}
$null = [IO.Directory]::CreateDirectory((Join-Path $root 'models'))
foreach ($f in $files) {
    if (-not (Get-Download $f[0] $f[1] $f[2])) { exit 1 }
}
if ($DownloadOnly) { exit 0 }
& $server --model $model @ServerArgs
exit $LASTEXITCODE

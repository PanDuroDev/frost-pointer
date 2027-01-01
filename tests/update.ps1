# Only local copies of the CI test harness run. No GitHub requests or real installation.
$ErrorActionPreference = 'Stop'
if (!$env:GITHUB_ACTIONS) { throw 'CI only' }
$source = Get-Content -Encoding UTF8 app/update.inc
. ([scriptblock]::Create(($source[1..($source.Length - 2)] -join [Environment]::NewLine)))
$current = '1.2.0'
$root = Join-Path $env:RUNNER_TEMP ('Frost fixture ' + [guid]::NewGuid())
$null = New-Item -ItemType Directory -Path $root
$file = [pscustomobject]@{
    name = 'frost-pointer.exe'
    state = 'uploaded'
    browser_download_url = 'https://github.com/PanDuroDev/frost-pointer/releases/download/v1.10.0/frost-pointer.exe'
    size = (Get-Item out/tools.exe).Length
    digest = 'sha256:' + (Get-FileHash out/tools.exe).Hash.ToLowerInvariant()
}
$release = [pscustomobject]@{ tag_name = 'v1.10.0'; draft = $false; prerelease = $false; assets = @($file) }
function Reject($action) {
    try { & $action } catch { return }
    throw 'Unexpected acceptance'
}
if (!(Select-Asset $release)) { throw 'Numeric comparison' }
foreach ($tag in 'v1.2.0','v1.1.9') {
    $release.tag_name = $tag
    if (Select-Asset $release) { throw 'Downgrade' }
}
$release.tag_name = 'v1.10.0-beta'
Reject { Select-Asset $release }
$release.tag_name = 'v1.10.0'
$release.prerelease = $true
Reject { Select-Asset $release }
$release.prerelease = $false
$url = $file.browser_download_url
$file.browser_download_url = $url.Replace('PanDuroDev','other')
Reject { Select-Asset $release }
$file.browser_download_url = $url
foreach ($name in 'fail.exe','success.exe') {
    $target = Join-Path $root $name
    $stage = $target + '.tmp'
    $backup = $target + '.bak'
    Copy-Item out/tools.exe $target
    [IO.File]::AppendAllText($target, 'old')
    $old = (Get-FileHash $target).Hash
    Copy-Item out/tools.exe $stage
    $hash = $file.digest
    $file.digest = 'sha256:' + ('0' * 64)
    Reject { Verify $stage $file }
    $file.digest = $hash
    if ($name -eq 'fail.exe') {
        Reject { Swap $target $stage $backup $file }
        if ((Get-FileHash $target).Hash -ne $old -or !(Test-Path $stage)) { throw 'Rollback' }
    } else {
        Swap $target $stage $backup $file
        if ((Get-FileHash $backup).Hash -ne $old) { throw 'Backup' }
        Verify $target $file
    }
}

# Exercise the actual embedded command, install signal, process exit and readiness handshake.
$exe = Join-Path $root 'fixture.exe'
Copy-Item out/tools.exe $exe
Copy-Item out/tools.exe (Join-Path $root 'payload.exe')
[IO.File]::AppendAllText($exe, 'old')
$process = Start-Process -FilePath $exe -ArgumentList '--fixture' -PassThru
if (!$process.WaitForExit(30000) -or $process.ExitCode -ne 0) { throw 'Embedded updater failed' }
for ($i = 0; $i -lt 150; $i++) {
    Start-Sleep -Milliseconds 100
    if ((Get-Item -LiteralPath $exe).Length -eq $file.size -and !(Get-ChildItem -LiteralPath $root | Where-Object { $_.Name.StartsWith('fixture.exe.') })) { break }
}
Verify $exe $file
if (Get-ChildItem -LiteralPath $root | Where-Object { $_.Name.StartsWith('fixture.exe.') }) { Get-ChildItem -LiteralPath $root; throw 'Update not acknowledged' }

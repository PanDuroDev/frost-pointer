LR"update(
$ErrorActionPreference = 'Stop'
$repo = 'PanDuroDev/frost-pointer'
$assetName = 'frost-pointer.exe'
function Say($en, $ar, $buttons = 0) {
    Add-Type -AssemblyName System.Windows.Forms
    $message = if ($arabic) { $ar } else { $en }
    [Windows.Forms.MessageBox]::Show($message, 'Frost Pointer', $buttons)
}

function Select-Asset($release) {
    if ($release.draft -ne $false -or $release.prerelease -ne $false -or
        $release.tag_name -cnotmatch '^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\z') { throw 'Invalid release' }
    $tag = $release.tag_name
    if ([version]$tag.Substring(1) -le [version]$current) { return }
    $files = @($release.assets | Where-Object name -CEQ $assetName)
    $file = $files[0]
    if ($files.Count -ne 1 -or $file.state -cne 'uploaded' -or
        $file.browser_download_url -cne ('https://github.com/' + $repo + '/releases/download/' + $tag + '/' + $assetName) -or
        $file.digest -cnotmatch '^sha256:[a-f0-9]{64}\z' -or $file.size -lt 1 -or $file.size -gt 100MB) { throw 'Invalid asset' }
    $file
}

function Verify($path, $file) {
    if ((Get-Item -LiteralPath $path).Length -ne $file.size -or
        ('sha256:' + (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash) -ne $file.digest) { throw 'Invalid download' }
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($path))
    try {
        if ($reader.ReadUInt16() -ne 0x5a4d) { throw 'Missing MZ' }
        $reader.BaseStream.Position = 60
        $reader.BaseStream.Position = $reader.ReadUInt32()
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) { throw 'Expected Windows x64' }
    } finally { $reader.Dispose() }
}

function Swap($target, $stage, $backup, $file) {
    $ready = [Threading.EventWaitHandle]::new($false, 'ManualReset', ('Local\FrostReady' + $PID))
    $changed = $false
    try {
        Verify $stage $file
        [IO.File]::Replace($stage, $target, $backup)
        $changed = $true
        $next = Start-Process -FilePath $target -ArgumentList ('--updated ' + $PID) -PassThru
        for ($i = 0; $i -lt 300 -and !$next.HasExited; $i++) {
            if ($ready.WaitOne(100)) { return }
        }
        throw 'Startup failed'
    } catch {
        if ($changed -and $next -and !$next.HasExited) {
            # Ask the new instance to shut down through its normal cursor cleanup.
            try {
                $stop = [Threading.EventWaitHandle]::OpenExisting(('Local\FrostStop' + $PID))
                $null = $stop.Set()
                $stop.Dispose()
            } catch {}
            if (!$next.WaitForExit(15000)) { throw 'Backup retained' }
        }
        if ([IO.File]::Exists($backup)) {
            if ([IO.File]::Exists($target)) { [IO.File]::Replace($backup, $target, $stage) }
            else { [IO.File]::Move($backup, $target) }
        }
        Start-Process -FilePath $target -ArgumentList '--updated 0'
        throw
    } finally { $ready.Dispose() }
}

function Update-Frost {
    $closing = $false
    try {
        $app = Get-Process -Id $appId
        $guard = Get-Process -Id $guardId
        # Keep both process handles valid even if shutdown finishes before WaitForExit.
        $null = $app.Handle
        $null = $guard.Handle
        $target = $app.Path
        if (!$target -or $target -ne $guard.Path) { throw 'Unknown guard' }
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $release = Invoke-RestMethod ('https://api.github.com/repos/' + $repo + '/releases/latest') -MaximumRedirection 0 -TimeoutSec 20
        $file = Select-Asset $release
        if (!$file) {
            if (!$automatic) { Say ('Up to date: ' + $current) ('لديك أحدث إصدار: ' + $current) }
            return
        }
        $tag = $release.tag_name
        if (!$automatic -and (Say ('Install ' + $tag + ' and restart?') ('تثبيت ' + $tag + ' وإعادة التشغيل؟') 4) -ne 'Yes') { return }
        $stage = $target + '.' + [guid]::NewGuid() + '.tmp'
        $backup = $stage + '.bak'
        Invoke-WebRequest -UseBasicParsing -Uri $file.browser_download_url -OutFile $stage -TimeoutSec 120
        Verify $stage $file
        $signal = [Threading.EventWaitHandle]::OpenExisting(('Local\FrostInstall' + $appId))
        $null = $signal.Set()
        $signal.Dispose()
        if (!$app.WaitForExit(20000) -or !$guard.WaitForExit(20000)) { throw 'Still running' }
        $closing = $true
        Swap $target $stage $backup $file
        [IO.File]::Delete($backup)
    } catch {
        if (!$automatic -or $closing) {
            Say 'Update failed. Check your connection and folder permissions.' 'تعذر التحديث. تحقق من الاتصال وصلاحية الكتابة في المجلد.'
        }
        exit 1
    } finally {
        if ($stage) { [IO.File]::Delete($stage) }
    }
}
)update"

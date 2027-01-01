LR"fixture(
function Say { throw 'Unexpected dialog' }
function Invoke-RestMethod {
    $script:payload = Join-Path (Split-Path -LiteralPath $target) 'payload.exe'
    $asset = [pscustomobject]@{
        name = $assetName
        state = 'uploaded'
        size = (Get-Item -LiteralPath $payload).Length
        digest = 'sha256:' + (Get-FileHash -LiteralPath $payload).Hash.ToLowerInvariant()
        browser_download_url = 'https://github.com/PanDuroDev/frost-pointer/releases/download/v99.0.0/frost-pointer.exe'
    }
    @{ draft = $false; prerelease = $false; tag_name = 'v99.0.0'; assets = @($asset) }
}
function Invoke-WebRequest($Uri, $OutFile, $TimeoutSec, [switch]$UseBasicParsing) {
    Copy-Item -LiteralPath $payload -Destination $OutFile
}
)fixture"

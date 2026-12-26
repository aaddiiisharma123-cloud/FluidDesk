# Optional launcher for the public FluidDesk repository. Run only from a
# permanent folder you control, with FluidDesk.exe next to this script.
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'FluidDesk.exe'
$state = Join-Path $PSScriptRoot 'installed-version.txt'
if (!(Test-Path -LiteralPath $exe)) { throw 'Put this script beside FluidDesk.exe first.' }
if (Get-Process -Name FluidDesk -ErrorAction SilentlyContinue) { Write-Warning 'Exit FluidDesk first.'; return }
$id = [Guid]::NewGuid().ToString('N')
$temp = Join-Path $PSScriptRoot "update-$id.tmp"
try {
    $api = 'https://api.github.com/repos/aaddiiisharma123-cloud/FluidDesk/releases/latest'
    $release = Invoke-RestMethod -Uri $api -TimeoutSec 10
    if ($release.tag_name -notmatch '^v[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Unrecognized release tag.' }
    $version = [version]($release.tag_name.Substring(1))
    $installed = [version]'1.0.0'
    if (Test-Path -LiteralPath $state) {
        $installed = [version]((Get-Content -LiteralPath $state -Raw).Trim())
    }
    if ($version -gt $installed) {
        $url = 'https://github.com/aaddiiisharma123-cloud/FluidDesk/releases/download/' + $release.tag_name
        $hash = (Invoke-WebRequest -UseBasicParsing -Uri "$url/SHA256SUMS.txt" -TimeoutSec 15).Content
        if ($hash -is [byte[]]) { $hash = [Text.Encoding]::ASCII.GetString($hash) }
        if ($hash.Trim() -notmatch '^([a-fA-F0-9]{64})\s+FluidDesk\.exe$') { throw 'Invalid checksum list.' }
        $expected = $Matches[1]
        Invoke-WebRequest -UseBasicParsing -Uri "$url/FluidDesk.exe" -OutFile $temp -TimeoutSec 45
        if ((Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash -ne $expected) { throw 'Checksum mismatch.' }
        [IO.File]::Replace($temp,$exe,($exe+'.bak'))
        Set-Content -LiteralPath $state -Value $version.ToString() -Encoding ASCII
    }
} catch { Write-Warning $_.Exception.Message }
finally { if(Test-Path -LiteralPath $temp){Remove-Item -LiteralPath $temp -ErrorAction SilentlyContinue} }
Start-Process -FilePath $exe

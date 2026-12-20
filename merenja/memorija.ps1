# Provera curenja memorije i handle-ova servera (poglavlje 5.3).
# Poredi server pre pravljenja resursa i posle urednog gasenja, prvo bez klijenata, a zatim pod
# opterecenjem Stress testa 2. Curenje bi se videlo kao razlika koja raste sa opterecenjem.
# Upotreba: powershell -ExecutionPolicy Bypass -File merenja\memorija.ps1 [-Ponuda 10000] [-Konfiguracija Release]
# Rezultat: merenja\rezultati\memorija_<ponuda>.txt
#
# UMDH je deo Debugging Tools for Windows. Pre merenja, jednom i kao administrator:
#   gflags /i ExchangeServer.exe +ust
#   reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\ExchangeServer.exe"
#       /v FrontEndHeapDebugOptions /t REG_DWORD /d 4 /f     (u jednom redu; UMDH ne cita Segment Heap)
# Posle merenja taj kljuc treba obrisati.
param([int]$Ponuda = 10000, [string]$Konfiguracija = 'Release')
$ErrorActionPreference = 'Stop'
$bin = (Resolve-Path (Join-Path $PSScriptRoot "..\x64\$Konfiguracija")).Path
$rezultati = Join-Path $PSScriptRoot 'rezultati'
$port = 27998
New-Item -ItemType Directory -Force $rezultati | Out-Null
$umdh = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\umdh.exe"
$imaUmdh = Test-Path $umdh
if (-not $imaUmdh) { Write-Warning 'UMDH nije instaliran; mere se samo Private Bytes i broj handle-ova.' }
$env:_NT_SYMBOL_PATH = $bin

function Read-Until($proces, [string]$tekst) {
    while ($null -ne ($linija = $proces.StandardOutput.ReadLine())) { if ($linija.StartsWith($tekst)) { return } }
    throw "Server se zavrsio pre poruke: $tekst"
}
function Save-Snapshot($proces, [string]$ime) {
    $proces.Refresh()
    if ($proces.HasExited) { throw "Server se zavrsio pre snimka: $ime" }
    if ($imaUmdh) {
        # UMDH vraca gresku i kada samo nema stekova poziva, pa se proverava sadrzaj snimka.
        $snimak = Join-Path $env:TEMP "ikp_umdh_$ime.txt"
        Remove-Item $snimak -ErrorAction SilentlyContinue
        cmd /c "`"$umdh`" -p:$($proces.Id) -f:`"$snimak`" >nul 2>&1"
        if (-not (Select-String -Path $snimak -Pattern 'bytes \+ .* by BackTrace' -Quiet)) { throw "UMDH snimak je prazan: $ime" }
    }
    [pscustomobject]@{ Trenutak = $ime; PrivateBytesKB = [int]($proces.PrivateMemorySize64 / 1KB); Handle = $proces.HandleCount }
}

# Pokrece i gasi jedan server. Za ponuda = 0 se nijedan klijent ne povezuje.
function Measure-Server([int]$ponuda) {
    $info = New-Object Diagnostics.ProcessStartInfo (Join-Path $bin 'ExchangeServer.exe'), "$port 4 2 2"
    $info.UseShellExecute = $false
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.EnvironmentVariables['IKP_UMDH_PAUZA'] = '1'
    $server = [Diagnostics.Process]::Start($info)
    $server.StandardInput.NewLine = "`n"   # posle 'exit' ne sme da ostane znak koji bi preskocio pauzu
    try {
        Read-Until $server 'PAUZA pre'
        $snimci = @(Save-Snapshot $server 'pre')
        $server.StandardInput.WriteLine()
        Read-Until $server 'Server slusa'
        $pocetak = Get-Date
        if ($ponuda -gt 0) {
            & (Join-Path $bin 'TraderClient.exe') load 50 $ponuda 10 127.0.0.1 $port | Out-Host
            if ($LASTEXITCODE) { throw 'Generator opterecenja je prijavio gresku' }
            $ostalo = 50 - ((Get-Date) - $pocetak).TotalSeconds   # sat 23 se zatvara u 48. sekundi
            if ($ostalo -gt 0) { Start-Sleep -Seconds $ostalo }
            $snimci += Save-Snapshot $server 'posle_testa'
        }
        $server.StandardInput.WriteLine('exit')
        Read-Until $server 'PAUZA posle'
        $snimci += Save-Snapshot $server 'posle_gasenja'
        $server.StandardInput.WriteLine()
        if (-not $server.WaitForExit(5000) -or $server.ExitCode -ne 0) { throw 'Server se nije uredno zavrsio' }
    }
    finally { if (-not $server.HasExited) { $server.Kill() } }

    "== Ponuda: $ponuda"
    ($snimci | Format-Table -AutoSize | Out-String -Width 100).Trim()
    if ($imaUmdh) {
        $razlika = Join-Path $env:TEMP 'ikp_umdh_razlika.txt'
        cmd /c "`"$umdh`" -d `"$env:TEMP\ikp_umdh_pre.txt`" `"$env:TEMP\ikp_umdh_posle_gasenja.txt`" -f:`"$razlika`" >nul 2>&1"
        'UMDH, posle_gasenja u odnosu na pre:'
        # Bez zaglavlja: ono sadrzi ime racunara i putanje.
        (Get-Content $razlika) -match '^[+-]|^\s+.*!|^Total' | ForEach-Object { "  $_" }
        Remove-Item $razlika, "$env:TEMP\ikp_umdh_*.txt" -ErrorAction SilentlyContinue
    }
    ''
}

$izlaz = @(Measure-Server 0) + @(Measure-Server $Ponuda)
$izlaz
$izlaz | Set-Content (Join-Path $rezultati "memorija_$Ponuda.txt") -Encoding ascii

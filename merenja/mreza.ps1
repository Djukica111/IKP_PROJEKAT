# Meri mrezni protok servera dok klijenti rade na drugom racunaru u istoj mrezi.
# Upotreba: powershell -ExecutionPolicy Bypass -File merenja\mreza.ps1 [-Port 27020] [-PrviSat 180] [-Uzoraka 240]
# Kada server krene, na drugom racunaru pre isteka PrviSat sekundi pokrenuti:
#   TraderClient.exe load 50 10000 10 <adresa servera> <port>
# Rezultat: merenja\rezultati\mreza.csv (jedan uzorak u sekundi) i zbirna tabela na ekranu.
param([int]$Port = 27020, [int]$PrviSat = 180, [int]$Uzoraka = 240, [string]$Konfiguracija = 'Release',
      [string]$Izlaz = (Join-Path $PSScriptRoot 'rezultati\mreza.csv'))
$ErrorActionPreference = 'Stop'
$slanje = 10   # trajanje slanja u sekundama

# Brojac procesa bi inace merio pogresan server.
if (Get-Process ExchangeServer -ErrorAction SilentlyContinue) { throw 'ExchangeServer vec radi; prvo ga ugasiti komandom exit' }

# Povezana kartica preko koje ide podrazumevana ruta; brojaci u imenu kartice menjaju neke znakove.
$povezane = @(Get-NetAdapter | Where-Object Status -eq 'Up' | ForEach-Object ifIndex)
$ruta = Get-NetRoute -DestinationPrefix '0.0.0.0/0' | Where-Object { $povezane -contains $_.ifIndex } | Sort-Object { $_.RouteMetric + $_.InterfaceMetric } | Select-Object -First 1
$kartica = (Get-NetAdapter -InterfaceIndex $ruta.ifIndex).InterfaceDescription -replace '\(', '[' -replace '\)', ']' -replace '[/#]', '_'
$adresa = (Get-NetIPAddress -InterfaceIndex $ruta.ifIndex -AddressFamily IPv4).IPAddress

$brojaci = "\Network Interface($kartica)\Bytes Received/sec",
    "\Network Interface($kartica)\Bytes Sent/sec",
    "\Network Interface($kartica)\Bytes Total/sec",
    '\Process(ExchangeServer)\% Processor Time',
    '\Process(ExchangeServer)\Private Bytes'
$lista = Join-Path $env:TEMP 'ikp_brojaci_mreza.txt'
$sirovo = Join-Path $env:TEMP 'ikp_mreza.csv'
$brojaci | Out-File $lista -Encoding ascii
Remove-Item $sirovo -ErrorAction SilentlyContinue

$info = New-Object Diagnostics.ProcessStartInfo
$info.FileName = (Resolve-Path (Join-Path $PSScriptRoot "..\x64\$Konfiguracija\ExchangeServer.exe")).Path
$info.Arguments = "$Port 4 $PrviSat 2"
$info.UseShellExecute = $false
$info.RedirectStandardInput = $true
[Console]::InputEncoding = [Text.Encoding]::ASCII   # UTF-8 bi na pocetak ulaza servera upisao BOM
$server = [Diagnostics.Process]::Start($info)
try {
    Start-Sleep -Seconds 1
    if ($server.HasExited) { throw 'Server nije pokrenut' }
    "Na drugom racunaru pokrenuti: TraderClient.exe load 50 10000 $slanje $adresa $Port"
    typeperf -cf $lista -si 1 -sc $Uzoraka -f CSV -o $sirovo -y | Out-Null
}
finally {
    if (-not $server.HasExited) {
        $server.StandardInput.NewLine = "`n"
        $server.StandardInput.WriteLine('exit')
        if (-not $server.WaitForExit(10000)) { $server.Kill() }
    }
}

# Ime racunara nije deo merenja, pa se uklanja iz zaglavlja.
(Get-Content $sirovo) -replace [regex]::Escape("\\$env:COMPUTERNAME"), '' | Set-Content $Izlaz -Encoding ascii
Remove-Item $lista, $sirovo

$kultura = [Globalization.CultureInfo]::InvariantCulture
$redovi = @(Import-Csv $Izlaz | Select-Object -Skip 1)   # prvi uzorak nema brzine
$imena = @($redovi[0].PSObject.Properties.Name | Select-Object -Skip 1)
function Get-Niz($ime, $od, $broj) {
    $redovi | Select-Object -Skip $od -First $broj | ForEach-Object { "$($_.$ime)".Trim() } |
        Where-Object { $_ } | ForEach-Object { [double]::Parse($_, $kultura) }
}

# Slanje je 10 uzastopnih sekundi sa najvecim ukupnim protokom; mirovanje je sve pre toga.
$ukupno = @(Get-Niz $imena[2] 0 $redovi.Count)
$pocetak = 0; $najvise = -1
for ($i = 0; $i + $slanje -le $ukupno.Count; ++$i) {
    $zbir = ($ukupno[$i..($i + $slanje - 1)] | Measure-Object -Sum).Sum
    if ($zbir -gt $najvise) { $najvise = $zbir; $pocetak = $i }
}
"`nUzoraka: $($redovi.Count). Slanje pocinje od uzorka $($pocetak + 1)."
foreach ($ime in $imena) {
    $tokom = Get-Niz $ime $pocetak $slanje | Measure-Object -Average -Maximum
    $pre = Get-Niz $ime 0 ([Math]::Max(0, $pocetak - 2)) | Measure-Object -Average
    $ime
    '    mirovanje {0,14}   prosek tokom slanja {1,14}   max {2,14}' -f ([double]$pre.Average).ToString('N1', $kultura),
        $tokom.Average.ToString('N1', $kultura), $tokom.Maximum.ToString('N1', $kultura)
}
exit $server.ExitCode

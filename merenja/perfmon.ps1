# Snima Performance Monitor brojace tokom Stress testa 2 (poglavlje 5.3).
# Upotreba: powershell -ExecutionPolicy Bypass -File merenja\perfmon.ps1 [-Konfiguracija Release]
# Network Interface ne broji lokalni saobracaj (127.0.0.1), pa ovde pokazuje samo ostale programe.
# Rezultat: merenja\rezultati\perfmon.csv (jedan uzorak u sekundi) i zbirna tabela na ekranu.
param([string]$Konfiguracija = 'Release')
$ErrorActionPreference = 'Stop'
$bin = Join-Path $PSScriptRoot "..\x64\$Konfiguracija"
$rezultati = Join-Path $PSScriptRoot 'rezultati'
$csv = Join-Path $rezultati 'perfmon.csv'
$uzoraka = 55   # test traje oko 49 s
New-Item -ItemType Directory -Force $rezultati | Out-Null

$brojaci = '\Processor(_Total)\% Processor Time',
    '\Process(ExchangeServer)\% Processor Time',
    '\Process(ExchangeServer)\Private Bytes',
    '\Process(ExchangeServer)\Thread Count',
    '\Process(ExchangeServer)\Handle Count',
    '\System\Context Switches/sec',
    '\Network Interface(*)\Bytes Total/sec'
$lista = Join-Path $env:TEMP 'ikp_brojaci.txt'
$sirovo = Join-Path $env:TEMP 'ikp_perfmon.csv'
$brojaci | Out-File $lista -Encoding ascii

# Test krece cim typeperf pocne da upisuje.
Remove-Item $sirovo -ErrorAction SilentlyContinue
$snimanje = Start-Process typeperf -ArgumentList "-cf `"$lista`" -si 1 -sc $uzoraka -f CSV -o `"$sirovo`" -y" -PassThru -WindowStyle Hidden
for ($i = 0; $i -lt 50 -and -not (Test-Path $sirovo); ++$i) { Start-Sleep -Milliseconds 200 }
& (Join-Path $bin 'IntegrationTests.exe') stress 50 10000 10 2 2
$kod = $LASTEXITCODE
$snimanje.WaitForExit()

# Ime racunara nije deo merenja, pa se uklanja iz zaglavlja.
(Get-Content $sirovo) -replace [regex]::Escape("\\$env:COMPUTERNAME"), '' | Set-Content $csv -Encoding ascii
Remove-Item $lista, $sirovo

$kultura = [Globalization.CultureInfo]::InvariantCulture
$redovi = Import-Csv $csv
"`nUzoraka: $($redovi.Count). Slanje traje prvih 10 s, a zatim se samo zatvaraju sati."
foreach ($ime in $redovi[0].PSObject.Properties.Name | Select-Object -Skip 1) {
    # Prazan uzorak znaci da server tada nije radio.
    $v = @($redovi | ForEach-Object { "$($_.$ime)".Trim() } | Where-Object { $_ } | ForEach-Object { [double]::Parse($_, $kultura) } | Where-Object { $_ -ge 0 })
    if ($v.Count) {
        $slanje = ($v | Select-Object -First 10 | Measure-Object -Average).Average
        $m = $v | Measure-Object -Average -Maximum
        $ime
        '    prosek tokom slanja {0,14}   prosek {1,14}   max {2,14}' -f $slanje.ToString('N1', $kultura), $m.Average.ToString('N1', $kultura), $m.Maximum.ToString('N1', $kultura)
    }
}
exit $kod

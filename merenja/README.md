# Merenja tokom Stress testa 2

50 trgovaca, 10.000 ponuda za 10 s i oko 10% povlacenja, deltaT = 2 s. Server ima 4 radne niti.
Release x64, server i klijenti na istom racunaru: AMD Ryzen 5 5600H (12 logickih procesora), Windows 11.
Pre merenja treba izgraditi ceo projekat u Release x64.

## Sistemske metrike

    powershell -ExecutionPolicy Bypass -File merenja\perfmon.ps1

Svi uzorci, po jedan u sekundi, su u `rezultati/perfmon.csv`.

| Brojac | Prosek tokom slanja | Prosek celog snimka | Max |
| --- | --- | --- | --- |
| Processor(_Total) % Processor Time | 8,2 % | 6,3 % | 24,6 % |
| Process(ExchangeServer) % Processor Time (100 % = jedno jezgro) | 6,5 % | 1,7 % | 21,5 % |
| Process(ExchangeServer) Private Bytes | 2,3 MB | 2,7 MB | 3,1 MB |
| Process(ExchangeServer) Thread Count | 11 | 10,2 | 11 |
| Process(ExchangeServer) Handle Count | 141 | 141 | 141 |
| System Context Switches/sec | 12.000 | 9.171 | 30.968 |

- Processor(_Total) i Context Switches/sec obuhvataju i klijente i ostale programe na racunaru.
- Server pravi 8 niti: glavnu, 4 radne, Market Closer, Sender i Acceptor. Ostale pravi Windows.
- Network Interface Bytes Total/sec ne broji lokalni saobracaj preko 127.0.0.1. Vrednosti u CSV fajlu
  zato nisu saobracaj berze. Za taj brojac klijenti moraju da rade na drugom racunaru.

## Memorija i handle-ovi (UMDH)

    powershell -ExecutionPolicy Bypass -File merenja\memorija.ps1
    powershell -ExecutionPolicy Bypass -File merenja\memorija.ps1 -Ponuda 600000

Skripta poredi snimak pre pravljenja resursa sa snimkom posle urednog gasenja. Potrebna podesavanja
za UMDH su opisana na pocetku skripte.

| Opterecenje | UMDH razlika u bajtovima | UMDH razlika u alokacijama | Handle-ovi pre / posle |
| --- | --- | --- | --- |
| Bez klijenata | +1.636 | +7 | 68 / 70 |
| 10.000 ponuda | -460 | +3 | 69 / 71 |
| 600.000 ponuda | -460 | +3 | 69 / 71 |

**Zakljucak:** razlika je ista za 10.000 i 600.000 ponuda, pa server ne curi memoriju ni handle-ove.
Mali ostatak postoji i bez ijednog klijenta.

- Private Bytes posle gasenja rastu sa opterecenjem (1,3 MB i 4,7 MB), jer Windows heap zadrzava deo
  oslobodjene memorije. UMDH broji samo memoriju koja nije oslobodjena.
- Na racunaru na kome je mereno UMDH nije zabelezio stekove poziva, pa su sve alokacije zbirno
  prikazane kao `BackTrace0`. Zato se zakljucak oslanja na poredjenje razlicitih opterecenja.

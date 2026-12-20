# Merenja tokom Stress testa 2

50 trgovaca, 10.000 ponuda za 10 s i oko 10% povlacenja, deltaT = 2 s. Server ima 4 radne niti.
Release x64, server i klijenti na istom racunaru: AMD Ryzen 5 5600H (12 logickih procesora), Windows 11.
Pre merenja treba izgraditi ceo projekat u Release x64.

## Odbijeni zahtevi

Prvi sati se zatvaraju dok ponude jos stizu, pa server deo zahteva odbija porukom ERROR_MSG sa kodom
MARKET_CLOSED i identifikatorom odbijenog zahteva. `IntegrationTests.exe stress` ispisuje ove brojeve.

| Zahtevi u Stress testu 2 | Broj |
| --- | --- |
| Prihvacene ponude | 9.033 |
| Uspesno povucene ponude | 315 |
| Odbijeni jer je sat zatvoren (967 ponuda i 62 povlacenja) | 1.029 |
| Povlacenja vec ispunjenih ponuda | 723 |
| **Ukupno, isto koliko je poslato** | **11.100** |

- Test automatski proverava da je ovaj zbir jednak broju poslatih zahteva, pa nijedan zahtev nije
  izgubljen ni obradjen dva puta.
- Odbijena ponuda ne ulazi u knjigu i ne moze da napravi transakciju. Da je napravi, kupljena i
  prodata kolicina ne bi bile jednake objavljenoj u HOUR_RESULT, a evaluator to proverava za svih
  24 sata. Scenario 5 proverava isti slucaj pojedinacno.

## Sistemske metrike

    powershell -ExecutionPolicy Bypass -File merenja\perfmon.ps1

Svi uzorci, po jedan u sekundi, su u `rezultati/perfmon.csv`.

| Brojac | Prosek tokom slanja | Prosek celog snimka | Max |
| --- | --- | --- | --- |
| Processor(_Total) % Processor Time | 6,6 % | 6,1 % | 14,9 % |
| Process(ExchangeServer) % Processor Time (100 % = jedno jezgro) | 6,5 % | 1,8 % | 27,1 % |
| Process(ExchangeServer) Private Bytes | 2,3 MB | 2,8 MB | 3,2 MB |
| Process(ExchangeServer) Thread Count | 11 | 10,2 | 11 |
| Process(ExchangeServer) Handle Count | 140 | 140 | 140 |
| System Context Switches/sec | 11.665 | 8.640 | 19.424 |

- Processor(_Total) i Context Switches/sec obuhvataju i klijente i ostale programe na racunaru.
- Server pravi 8 niti: glavnu, 4 radne, Market Closer, Sender i Acceptor. Ostale pravi Windows.
- Network Interface Bytes Total/sec ne broji lokalni saobracaj preko 127.0.0.1. Vrednosti u CSV fajlu
  zato nisu saobracaj berze. Mrezni protok je izmeren posebno, sa klijentima na drugom racunaru.

## Mrezni protok izmedju dva racunara

    powershell -ExecutionPolicy Bypass -File merenja\mreza.ps1

Kada server krene, na drugom racunaru se pokrece
`TraderClient.exe load 50 10000 10 <adresa servera> 27020`. Racunari su bili u istoj Wi-Fi mrezi.
Svi uzorci su u `rezultati/mreza.csv`. Za razliku od Stress testa 2, sati se ovde zatvaraju posle
slanja, a ne tokom njega.

| Brojac (Wi-Fi kartica servera) | Mirovanje | Prosek tokom slanja | Max |
| --- | --- | --- | --- |
| Network Interface Bytes Received/sec | 2,7 KB/s | 116,7 KB/s | 124,3 KB/s |
| Network Interface Bytes Sent/sec | 5,5 KB/s | 188,4 KB/s | 206,9 KB/s |
| Network Interface Bytes Total/sec | 8,2 KB/s | 305,1 KB/s | 327,6 KB/s |

Klijenti: 10.000 od 10.000 ponuda prihvaceno, 0 zahteva bez odgovora, 0 prekinutih veza.

| Latencija preko Wi-Fi mreze | Min | Prosek | P95 | Max |
| --- | --- | --- | --- | --- |
| OFFER_ACK | 4,7 ms | 24,8 ms | 56,3 ms | 329,5 ms |
| TRADE_EXEC | 4,9 ms | 25,4 ms | 58,7 ms | 329,5 ms |

- 1 KB je 1.000 bajtova. Mirovanje je protok ostalih programa pre slanja, oko 3 % izmerenog.
- Same poruke protokola cine oko 143 KB/s. Ostatak su uglavnom TCP/IP i Ethernet zaglavlja i TCP
  potvrde, jer je `TCP_NODELAY` ukljucen, pa male poruke cesto idu u zasebnim paketima.
- Protok je oko 2,4 Mbit/s, sto je oko 1,4 % brzine Wi-Fi veze servera (180 Mbit/s).
- Na istom racunaru P95 je ispod 2,5 ms, pa vecinu latencije ovde unosi Wi-Fi mreza.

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

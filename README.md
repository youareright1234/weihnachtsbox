# Weihnachtsbox

Ein Adventskalender zum Hören: Wenn man den Deckel der Box öffnet, gehen je nach Adventswoche 1 bis 4 LED-Kerzen an. Danach kommt eine Begrüßung passend zur Tageszeit und vom 1. bis 24. Dezember eine persönliche Botschaft plus ein Kapitel einer Hörgeschichte.

Gebaut mit Arduino Nano, Tiny RTC (DS1307) und DFPlayer Mini.

📝 **Blog-Artikel zum Projekt, mit Bildern und der Geschichte dahinter:** [bkluestraeten.de/adventskiste](https://bkluestraeten.de/adventskiste/)

![Verdrahtung auf der Steckplatine](docs/verdrahtung.svg)

## Ablauf

Die Box hat keine Taster. Das Öffnen des Deckels schaltet den Strom ein, und der Ablauf startet einmal:

1. Datum und Uhrzeit von der RTC lesen
2. Kerzen nach Adventswoche einschalten (1. bis 4. Advent)
3. Begrüßung je nach Tageszeit: Morgen (ab 5 Uhr), Mittag (ab 11 Uhr), Abend (ab 17 Uhr)
4. Inhalt je nach Datum:

| Datum | Was gespielt wird |
|---|---|
| vor dem 1.12. | zufälliger „Zu früh!“-Spruch |
| 1.–24.12. | persönliche Botschaft + Hörspielkapitel des Tages |
| nach dem 24.12. | „Der Kalender ist vorbei“ |

Die Adventssonntage werden berechnet: Der 4. Advent ist der letzte Sonntag am oder vor dem 24.12., die anderen liegen je 7 Tage davor. Du stellst nur das Jahr ein.

Die Kerzen leuchten, bis der Deckel wieder geschlossen wird.

## Hardware

| Bauteil | Anzahl |
|---|---|
| Arduino Nano (ATmega328) | 1 |
| DFPlayer Mini + microSD-Karte | 1 |
| Tiny RTC DS1307 + LIR2032 | 1 |
| LED 5 mm, warmweiß oder gelb | 4 |
| Widerstand 220 Ω | 4 |
| Widerstand 1 kΩ | 1 |
| Lautsprecher 4–8 Ω, max. 3 W | 1 |
| Mikroschalter mit Hebel (Deckel) | 1 |
| 9-V-Block + Clip | 1 |
| Step-Down-Wandler 9 V → 5 V | 1 |

### Anschlüsse

| Von | Nach |
|---|---|
| 9 V + | Mikroschalter COM, NC → Step-Down IN+ |
| 9 V − | Step-Down IN− |
| Step-Down OUT+ / OUT− | 5-V- und GND-Schiene |
| Nano 5V / GND | 5-V- und GND-Schiene |
| RTC VCC / GND | 5-V- und GND-Schiene |
| RTC SDA / SCL | Nano A4 / A5 |
| DFPlayer VCC / GND | 5-V- und GND-Schiene |
| DFPlayer TX | Nano D2 |
| DFPlayer RX | 1 kΩ → Nano D3 |
| DFPlayer SPK_1 / SPK_2 | Lautsprecher |
| Nano D9, D10, D11, D12 | je 220 Ω → LED (Kerze 1–4) → GND |
| Nano A7 | nicht beschalten (Rauschquelle für den Zufallsgenerator) |

Hinweise:

- Der Mikroschalter hängt an **COM und NC**. Der geschlossene Deckel drückt den Hebel, dann ist der Stromkreis offen.
- Einstellbare Step-Down-Wandler vor dem Anschließen ohne Last auf 5,0 V einstellen. Die 5 V gehen auf den `5V`-Pin des Nano, nicht auf `VIN`.
- Die Tiny RTC lädt ihre Knopfzelle. Setze deshalb eine LIR2032 ein. Mit einer normalen CR2032 musst du vorher Diode und Ladewiderstand von der Platine entfernen.
- Ohne den 1-kΩ-Widerstand vor DFPlayer-RX brummt der Lautsprecher.

## SD-Karte

Die Karte FAT32 formatieren und die Dateien in nummerierten Ordnern ablegen. Die Dateinamen **müssen mit drei Ziffern beginnen**, danach darf beliebiger Text folgen, z. B. `001_morgen.mp3`.

```
/01/001.mp3   Begrüßung Morgen
/01/002.mp3   Begrüßung Mittag
/01/003.mp3   Begrüßung Abend
/02/001.mp3   „Zu früh!“-Sprüche, beliebig viele (zufällige Auswahl)
/02/002.mp3
/03/001.mp3   persönliche Botschaft für den 1.12.
 …
/03/024.mp3   persönliche Botschaft für den 24.12.
/04/001.mp3   Hörspielkapitel 1
 …
/04/024.mp3   Hörspielkapitel 24
/05/001.mp3   „Der Kalender ist vorbei“
```

Keine versteckten Dateien mitkopieren, z. B. die `._`-Dateien von macOS. Der DFPlayer zählt sie mit, und dann wählt die Box in Ordner 02 Dateien aus, die es nicht gibt.

## Software

Das Projekt nutzt [PlatformIO](https://platformio.org/). Die Bibliotheken (RTClib, DFRobotDFPlayerMini) werden automatisch installiert.

```sh
pio run -t upload
pio device monitor
```

Falls der Upload mit „not in sync“ abbricht, in `platformio.ini` `board = nanoatmega328new` eintragen. Das betrifft neuere Nanos und viele Klone.

Alle Einstellungen stehen in [`include/config.h`](include/config.h): Pins, Kalenderjahr, Tageszeiten, Ordner und Lautstärke.

### Uhr stellen

Wähle eine der beiden Möglichkeiten:

- In `config.h` `RTC_FORCE_SET_TO_COMPILE_TIME` auf `1` setzen, flashen und die Box einmal starten. Danach wieder auf `0` setzen und erneut flashen.
- Im Testmodus mit dem Befehl `u TT.MM.JJJJ hh:mm:ss` stellen.

### Testmodus

Mit `TEST_MODE 1` startet die Box keinen automatischen Ablauf. Sie wartet auf Befehle im seriellen Monitor (115200 Baud). So lässt sich jeder Kalendertag prüfen, ohne auf Dezember zu warten.

| Befehl | Funktion |
|---|---|
| `h` | Hilfe |
| `r` | Ablauf mit der echten RTC-Zeit |
| `d 13.12.2026 18:30` | Ablauf mit simuliertem Datum (die RTC bleibt unverändert) |
| `a` | Übersicht 25.11.–27.12. mit Kerzenzahl und Dateien, ohne Abspielen |
| `k 3` | 3 Kerzen einschalten |
| `p 4 12` | Datei `/04/012.mp3` abspielen |
| `v 20` | Lautstärke 0–30 |
| `c` | RTC-Zeit anzeigen |
| `u 01.12.2026 07:30:00` | RTC stellen |
| `s` / `x` | während der Wiedergabe: Datei überspringen / Ablauf abbrechen |

### Fehleranzeige

Ohne Display melden die Kerzen Fehler durch Blinken:

- **1× blinken (dauerhaft):** RTC nicht gefunden. Ohne Datum läuft nichts.
- **2× blinken:** DFPlayer oder SD-Karte nicht gefunden. Die Kerzen leuchten trotzdem.

## Vor dem Verschenken

- [ ] `CALENDAR_YEAR` in `config.h` prüfen
- [ ] RTC gestellt, `RTC_FORCE_SET_TO_COMPILE_TIME 0`
- [ ] `TEST_MODE 0` (und gern `DEBUG 0`), neu geflasht
- [ ] alle Dateien mit `a` und ein paar Tagen mit `d …` getestet
- [ ] LIR2032 in der RTC, frischer 9-V-Block

## Lizenz

[MIT](LICENSE)

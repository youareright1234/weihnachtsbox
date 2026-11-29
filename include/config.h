#pragma once
#include <Arduino.h>

// ============================================================================
//  Weihnachtsbox – Konfiguration
// ============================================================================

// ---------------------------------------------------------------- Debug -----
#define DEBUG 1                 // 1 = Ausgaben auf dem seriellen Monitor
#define SERIAL_BAUD 115200

// TEST_MODE 1: Beim Start läuft KEIN automatischer Ablauf, stattdessen wartet
//              die Box auf Befehle im seriellen Monitor ("h" = Hilfe).
// TEST_MODE 0: Normalbetrieb. Befehle funktionieren trotzdem, sobald der
//              automatische Ablauf beendet ist (solange DEBUG 1 ist).
// Vor dem Verschenken: TEST_MODE 0 (und gern DEBUG 0) setzen und flashen!
#define TEST_MODE 0

#if TEST_MODE && !DEBUG
  #error "TEST_MODE braucht DEBUG 1 (serieller Monitor)"
#endif

// ---------------------------------------------------------------- Pins ------
// DFPlayer: Arduino-RX (D2) <- DFPlayer-TX,  Arduino-TX (D3) -> DFPlayer-RX
// (zwischen D3 und DFPlayer-RX einen 1 kOhm Widerstand einsetzen, sonst brummt's)
const uint8_t PIN_DF_RX = 2;
const uint8_t PIN_DF_TX = 3;

const uint8_t CANDLE_PINS[4] = {9, 10, 11, 12};

// Unbeschalteter Analogpin als Rauschquelle für den Zufallsgenerator
const uint8_t PIN_RANDOM_SEED = A7;

// ------------------------------------------------------------- Kalender -----
const uint16_t CALENDAR_YEAR = 2026;
const uint8_t  CALENDAR_FIRST_DAY = 1;   // 01.12.
const uint8_t  CALENDAR_LAST_DAY  = 24;  // 24.12.

// ------------------------------------------------------------ Tageszeit -----
// Morgen:  MORNING_START  .. NOON_START-1
// Mittag:  NOON_START     .. EVENING_START-1
// Abend:   EVENING_START  .. MORNING_START-1 (über Mitternacht)
const uint8_t MORNING_START = 5;
const uint8_t NOON_START    = 11;
const uint8_t EVENING_START = 17;

// ------------------------------------------------------------ SD-Karte ------
// Ordnerstruktur: /01/001.mp3 ... (Dateinamen MÜSSEN mit 3 Ziffern beginnen)
const uint8_t FOLDER_GREETING = 1;   // 001 = Morgen, 002 = Mittag, 003 = Abend
const uint8_t FOLDER_TOO_EARLY = 2;  // beliebig viele, zufällige Auswahl
const uint8_t FOLDER_PERSONAL = 3;   // 001..024
const uint8_t FOLDER_STORY    = 4;   // 001..024
const uint8_t FOLDER_FINISHED = 5;   // 001

const uint8_t FILE_GREETING_MORNING = 1;
const uint8_t FILE_GREETING_NOON    = 2;
const uint8_t FILE_GREETING_EVENING = 3;

// Fallback, falls der DFPlayer die Anzahl der Dateien in Ordner 02 nicht liefert
const uint8_t TOO_EARLY_FILE_COUNT_FALLBACK = 3;

// --------------------------------------------------------------- Audio ------
const uint8_t  DF_VOLUME = 20;                    // 0..30
const uint32_t TRACK_TIMEOUT_MS = 30UL * 60UL * 1000UL; // Sicherheitsnetz pro Datei

// ----------------------------------------------------------------- RTC ------
// Einmalig auf 1 setzen, flashen, Box starten -> RTC wird auf die Compile-Zeit
// gesetzt. Danach wieder auf 0 setzen und erneut flashen!
#define RTC_FORCE_SET_TO_COMPILE_TIME 0

// ============================================================================
//  Weihnachtsbox
//  Arduino Nano + Tiny RTC (DS1307) + DFPlayer Mini + 4 LED-Kerzen
//
//  Ablauf (einmalig pro Einschalten – Deckel auf = Strom an):
//    1. Initialisierung, Datum/Uhrzeit von der RTC lesen
//    2. Kerzen entsprechend der Adventswoche einschalten
//    3. Begrüßung je nach Tageszeit (Ordner 01)
//    4. Je nach Datum:
//         vor 01.12.     -> zufällige "zu früh"-Datei   (Ordner 02)
//         01.12.–24.12.  -> persönlicher Text (03) + Hörspielkapitel (04)
//         nach 24.12.    -> "Kalender vorbei"            (Ordner 05)
//
//  Testmodus: siehe TEST_MODE in config.h, Befehle mit "h" im seriellen Monitor
// ============================================================================

#include <Arduino.h>
#include <Wire.h>
#include <SoftwareSerial.h>
#include <RTClib.h>
#include <DFRobotDFPlayerMini.h>

#include "config.h"

#if DEBUG
  #define LOG(x)   Serial.print(x)
  #define LOGLN(x) Serial.println(x)
#else
  #define LOG(x)
  #define LOGLN(x)
#endif

// ---------------------------------------------------------------- Objekte ---
RTC_DS1307          rtc;
SoftwareSerial      dfSerial(PIN_DF_RX, PIN_DF_TX);
DFRobotDFPlayerMini dfPlayer;

bool rtcOk = false;
bool dfOk  = false;
bool abortSequence = false;   // im Test: "x" bricht den laufenden Ablauf ab

enum class CalendarPhase { TooEarly, Advent, Finished };

// ============================================================================
//  Datumslogik
// ============================================================================

// Datum des 4. Advents = letzter Sonntag am oder vor dem 24.12.
DateTime fourthAdvent(uint16_t year) {
  uint8_t dow = DateTime(year, 12, 24).dayOfTheWeek(); // 0 = Sonntag
  return DateTime(year, 12, 24 - dow);
}

// Anzahl der Kerzen, die heute brennen (0..4)
uint8_t candlesForDate(const DateTime& now) {
  if (now.year() > CALENDAR_YEAR) return 4;   // nach dem Kalenderjahr: alle an
  if (now.year() < CALENDAR_YEAR) return 0;

  DateTime today(now.year(), now.month(), now.day());
  DateTime advent4 = fourthAdvent(now.year());

  uint8_t count = 0;
  for (int8_t i = 3; i >= 0; --i) {
    // 1. Advent = 4. Advent - 21 Tage, usw.
    DateTime advent = advent4 - TimeSpan(i * 7, 0, 0, 0);
    if (today.unixtime() >= advent.unixtime()) count++;
  }
  return count;
}

CalendarPhase phaseForDate(const DateTime& now) {
  if (now.year() < CALENDAR_YEAR) return CalendarPhase::TooEarly;
  if (now.year() > CALENDAR_YEAR) return CalendarPhase::Finished;
  if (now.month() < 12)           return CalendarPhase::TooEarly;
  if (now.day() < CALENDAR_FIRST_DAY) return CalendarPhase::TooEarly;
  if (now.day() > CALENDAR_LAST_DAY)  return CalendarPhase::Finished;
  return CalendarPhase::Advent;
}

uint8_t greetingFileForHour(uint8_t hour) {
  if (hour >= MORNING_START && hour < NOON_START)    return FILE_GREETING_MORNING;
  if (hour >= NOON_START    && hour < EVENING_START) return FILE_GREETING_NOON;
  return FILE_GREETING_EVENING;
}

// ============================================================================
//  Kerzen
// ============================================================================

void setupCandles() {
  for (uint8_t i = 0; i < 4; ++i) {
    pinMode(CANDLE_PINS[i], OUTPUT);
    digitalWrite(CANDLE_PINS[i], LOW);
  }
}

void showCandles(uint8_t count) {
  for (uint8_t i = 0; i < 4; ++i) {
    digitalWrite(CANDLE_PINS[i], i < count ? HIGH : LOW);
  }
}

// Fehleranzeige: alle Kerzen blinken n-mal (1 = RTC, 2 = DFPlayer)
void blinkError(uint8_t code) {
  for (uint8_t r = 0; r < code; ++r) {
    showCandles(4); delay(250);
    showCandles(0); delay(250);
  }
  delay(800);
}

// ============================================================================
//  Audio
// ============================================================================

// Prüft während der Wiedergabe auf Test-Tasten: s = überspringen, x = abbrechen
// Rückgabe true = aktuelle Datei beenden
bool checkSkipKeys() {
#if DEBUG
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 's' || c == 'S') { LOGLN(F("  -> übersprungen")); return true; }
    if (c == 'x' || c == 'X') { LOGLN(F("  -> Ablauf abgebrochen")); abortSequence = true; return true; }
  }
#endif
  return false;
}

// Spielt eine Datei und wartet, bis sie fertig ist (oder Timeout / Skip)
void playAndWait(uint8_t folder, uint8_t file) {
  if (abortSequence) return;
  LOG(F("Spiele ")); LOG(folder); LOG('/'); LOGLN(file);
  if (!dfOk) return;

  // Alte Meldungen verwerfen
  while (dfPlayer.available()) dfPlayer.readType();

  dfPlayer.playFolder(folder, file);
  uint32_t start = millis();
  delay(300); // DFPlayer Zeit zum Starten geben

  while (millis() - start < TRACK_TIMEOUT_MS) {
    if (checkSkipKeys()) { dfPlayer.stop(); break; }
    if (dfPlayer.available()) {
      uint8_t type = dfPlayer.readType();
      if (type == DFPlayerPlayFinished) {
        LOGLN(F("  -> fertig"));
        break;
      }
      if (type == DFPlayerError) {
        LOG(F("  -> DFPlayer Fehler ")); LOG(dfPlayer.read());
        LOGLN(F(" (Datei vorhanden?)"));
        break;
      }
    }
    delay(10);
  }

  // Der DFPlayer schickt "fertig" oft doppelt -> kurz warten und leeren
  delay(200);
  while (dfPlayer.available()) dfPlayer.readType();
}

uint8_t randomTooEarlyFile() {
  int count = dfOk ? dfPlayer.readFileCountsInFolder(FOLDER_TOO_EARLY) : -1;
  if (count <= 0 || count > 255) count = TOO_EARLY_FILE_COUNT_FALLBACK;
  LOG(F("Dateien in Ordner 02: ")); LOGLN(count);
  return random(1, count + 1);
}

// ============================================================================
//  Hauptablauf
// ============================================================================

void printDateTime(const DateTime& t) {
#if DEBUG
  char buf[] = "DD.MM.YYYY hh:mm:ss";
  Serial.println(t.toString(buf));
#endif
}

// Kompletter Ablauf für ein (echtes oder simuliertes) Datum
void runSequence(const DateTime& now) {
  abortSequence = false;
  LOG(F("Datum: ")); printDateTime(now);

  // 1. Kerzen
  uint8_t candles = candlesForDate(now);
  LOG(F("Kerzen: ")); LOGLN(candles);
  showCandles(candles);

  // 2. Begrüßung
  playAndWait(FOLDER_GREETING, greetingFileForHour(now.hour()));

  // 3. Inhalt je nach Datum
  switch (phaseForDate(now)) {
    case CalendarPhase::TooEarly:
      LOGLN(F("Phase: zu früh"));
      playAndWait(FOLDER_TOO_EARLY, randomTooEarlyFile());
      break;

    case CalendarPhase::Advent:
      LOG(F("Phase: Advent, Tag ")); LOGLN(now.day());
      playAndWait(FOLDER_PERSONAL, now.day());
      playAndWait(FOLDER_STORY,    now.day());
      break;

    case CalendarPhase::Finished:
      LOGLN(F("Phase: vorbei"));
      playAndWait(FOLDER_FINISHED, 1);
      break;
  }
  LOGLN(F("Ablauf beendet."));
}

// ============================================================================
//  Testmodus (serielle Befehle)
// ============================================================================
#if DEBUG

void printHelp() {
  Serial.println(F(
    "\n--- Testmodus: Befehle ---\n"
    "h                      Hilfe\n"
    "r                      Ablauf mit echter RTC-Zeit\n"
    "d TT.MM.JJJJ [hh:mm]   Ablauf mit simuliertem Datum (RTC bleibt unverändert)\n"
    "                       z.B. d 13.12.2026 18:30\n"
    "a                      Übersicht 25.11.-27.12. (ohne Abspielen)\n"
    "k N                    N Kerzen einschalten (0-4)\n"
    "p OO DDD               Einzelne Datei spielen, z.B. p 4 12\n"
    "v N                    Lautstärke 0-30\n"
    "c                      RTC-Zeit anzeigen\n"
    "u TT.MM.JJJJ hh:mm:ss  RTC-Uhr stellen\n"
    "Während der Wiedergabe: s = Datei überspringen, x = Ablauf abbrechen\n"));
}

bool validDate(int d, int m, int y, int hh, int mm, int ss) {
  return y >= 2000 && y <= 2099 && m >= 1 && m <= 12 && d >= 1 && d <= 31 &&
         hh >= 0 && hh < 24 && mm >= 0 && mm < 60 && ss >= 0 && ss < 60;
}

const char* phaseName(CalendarPhase p) {
  switch (p) {
    case CalendarPhase::TooEarly: return "zu frueh";
    case CalendarPhase::Advent:   return "Advent  ";
    default:                      return "vorbei  ";
  }
}

void printOverview() {
  static const char days[7][3] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
  Serial.println(F("\nDatum      Tag Kerzen Phase     Dateien"));
  DateTime t(CALENDAR_YEAR, 11, 25, 12, 0, 0);
  DateTime end(CALENDAR_YEAR, 12, 27, 12, 0, 0);
  char buf[12];
  while (t.unixtime() <= end.unixtime()) {
    CalendarPhase p = phaseForDate(t);
    snprintf(buf, sizeof(buf), "%02d.%02d.%04d", t.day(), t.month(), t.year());
    Serial.print(buf); Serial.print(' ');
    Serial.print(days[t.dayOfTheWeek()]); Serial.print("  ");
    Serial.print(candlesForDate(t)); Serial.print("      ");
    Serial.print(phaseName(p)); Serial.print("  ");
    if (p == CalendarPhase::Advent) {
      snprintf(buf, sizeof(buf), "03/%03d", t.day()); Serial.print(buf);
      snprintf(buf, sizeof(buf), " 04/%03d", t.day()); Serial.print(buf);
    } else if (p == CalendarPhase::TooEarly) {
      Serial.print(F("02/zufall"));
    } else {
      Serial.print(F("05/001"));
    }
    Serial.println();
    t = t + TimeSpan(1, 0, 0, 0);
  }
}

void handleCommand(char* line) {
  while (*line == ' ') line++;
  char cmd = *line;
  char* args = line + 1;
  int a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;

  switch (cmd) {
    case 'h': case 'H': case '?':
      printHelp();
      break;

    case 'r': case 'R':
      if (!rtcOk) { Serial.println(F("RTC nicht verfügbar")); break; }
      runSequence(rtc.now());
      break;

    case 'd': case 'D': {
      int n = sscanf(args, "%d.%d.%d %d:%d", &a, &b, &c, &d, &e);
      if (n < 3) { Serial.println(F("Format: d TT.MM.JJJJ [hh:mm]")); break; }
      if (n < 5) {                       // keine Uhrzeit -> aktuelle RTC-Zeit
        DateTime now = rtcOk ? rtc.now() : DateTime(2000, 1, 1, 12, 0, 0);
        d = now.hour(); e = now.minute();
      }
      if (!validDate(a, b, c, d, e, 0)) { Serial.println(F("Ungültiges Datum")); break; }
      runSequence(DateTime(c, b, a, d, e, 0));
      break;
    }

    case 'a': case 'A':
      printOverview();
      break;

    case 'k': case 'K':
      if (sscanf(args, "%d", &a) == 1 && a >= 0 && a <= 4) {
        showCandles(a);
        Serial.print(F("Kerzen: ")); Serial.println(a);
      } else Serial.println(F("Format: k 0-4"));
      break;

    case 'p': case 'P':
      if (sscanf(args, "%d %d", &a, &b) == 2 && a >= 1 && a <= 99 && b >= 1 && b <= 255) {
        abortSequence = false;
        playAndWait(a, b);
      } else Serial.println(F("Format: p Ordner Datei, z.B. p 3 7"));
      break;

    case 'v': case 'V':
      if (sscanf(args, "%d", &a) == 1 && a >= 0 && a <= 30) {
        if (dfOk) dfPlayer.volume(a);
        Serial.print(F("Lautstärke: ")); Serial.println(a);
      } else Serial.println(F("Format: v 0-30"));
      break;

    case 'c': case 'C':
      if (!rtcOk) { Serial.println(F("RTC nicht verfügbar")); break; }
      Serial.print(F("RTC: ")); printDateTime(rtc.now());
      break;

    case 'u': case 'U':
      if (!rtcOk) { Serial.println(F("RTC nicht verfügbar")); break; }
      if (sscanf(args, "%d.%d.%d %d:%d:%d", &a, &b, &c, &d, &e, &f) >= 5 &&
          validDate(a, b, c, d, e, f)) {
        rtc.adjust(DateTime(c, b, a, d, e, f));
        Serial.print(F("RTC gestellt: ")); printDateTime(rtc.now());
      } else Serial.println(F("Format: u TT.MM.JJJJ hh:mm:ss"));
      break;

    case 's': case 'S': case 'x': case 'X':
      break; // nur während der Wiedergabe relevant

    default:
      Serial.println(F("Unbekannter Befehl, 'h' für Hilfe"));
  }
}

// Liest Zeichen ohne zu blockieren und führt komplette Zeilen aus
void pollSerialCommands() {
  static char buf[40];
  static uint8_t len = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\r' || ch == '\n') {
      if (len > 0) {
        buf[len] = '\0';
        Serial.print(F("> ")); Serial.println(buf);
        handleCommand(buf);
        len = 0;
      }
    } else if (len < sizeof(buf) - 1) {
      buf[len++] = ch;
    }
  }
}

#endif // DEBUG

// ============================================================================
//  Setup / Loop
// ============================================================================

void setupRandom() {
  uint32_t seed = rtcOk ? rtc.now().unixtime() : 0;
  for (uint8_t i = 0; i < 16; ++i) seed = (seed << 1) ^ analogRead(PIN_RANDOM_SEED);
  randomSeed(seed);
}

void setupRtc() {
  Wire.begin();
  if (!rtc.begin()) {
    LOGLN(F("RTC nicht gefunden!"));
    return;
  }
  rtcOk = true;

#if RTC_FORCE_SET_TO_COMPILE_TIME
  rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  LOGLN(F("RTC auf Compile-Zeit gesetzt (RTC_FORCE_SET_TO_COMPILE_TIME wieder auf 0 setzen!)"));
#else
  if (!rtc.isrunning()) {
    LOGLN(F("RTC lief nicht -> setze Compile-Zeit"));
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }
#endif
}

void setupDfPlayer() {
  dfSerial.begin(9600);
  delay(1000); // DFPlayer braucht nach dem Einschalten etwas Zeit (SD-Karte)
  if (!dfPlayer.begin(dfSerial, /*isACK=*/true, /*doReset=*/true)) {
    LOGLN(F("DFPlayer nicht gefunden / keine SD-Karte!"));
    return;
  }
  dfOk = true;
  dfPlayer.setTimeOut(500);
  dfPlayer.volume(DF_VOLUME);
  dfPlayer.EQ(DFPLAYER_EQ_NORMAL);
  dfPlayer.outputDevice(DFPLAYER_DEVICE_SD);
  delay(200);
}

void setup() {
#if DEBUG
  Serial.begin(SERIAL_BAUD);
  LOGLN(F("\n=== Weihnachtsbox ==="));
#endif

  setupCandles();
  setupRtc();
  setupDfPlayer();
  setupRandom();

  if (rtcOk) { LOG(F("RTC: ")); printDateTime(rtc.now()); }

#if TEST_MODE
  if (!rtcOk) LOGLN(F("WARNUNG: RTC fehlt"));
  if (!dfOk)  LOGLN(F("WARNUNG: DFPlayer fehlt"));
  LOGLN(F("TEST_MODE aktiv - kein automatischer Ablauf."));
  printHelp();
#else
  if (!rtcOk) {
    // Ohne Datum können wir nichts Sinnvolles tun
    while (true) blinkError(1);
  }
  if (!dfOk) blinkError(2); // weiter, damit wenigstens die Kerzen leuchten

  runSequence(rtc.now());
  LOGLN(F("Kerzen bleiben an, bis der Deckel geschlossen wird."));
#endif
}

void loop() {
#if DEBUG
  pollSerialCommands();
#endif
  // Platz für spätere Erweiterungen (z. B. Kerzenflackern per PWM auf D9–D11).
}

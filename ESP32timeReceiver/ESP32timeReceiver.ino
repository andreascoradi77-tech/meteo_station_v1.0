#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
// Zustände der WLAN-Verbindung
typedef enum Zustaende {
  STARTCONNECTION,
  REQUESTINGIP,
  CONNECTED,
  DISCONNECTED,
} Zustaende_t;
//initialer Zustand
Zustaende_t aktuellerZustand = STARTCONNECTION;
// NVS-Objekt für gespeicherte WLAN-Credentials
Preferences prefs;

char wlanSsid[33];
char wlanPassword[64];
// UART-Objekt für die Kommunikation mit dem anderen Mikrocontroller
HardwareSerial meineUART(1);
// Zeitstempel für Verbindungsversuche
unsigned long versuchsStart = 0;
unsigned long letzterVersuch = 0;
int fehlerZaehler = 0;
// Zeitlimits
const unsigned long VERBINDUNGS_TIMEOUT = 15000UL;  // 15 s pro Versuch
const unsigned long RETRY_PAUSE = 5000UL;           //  5 s nach Fehler
const unsigned long RECHECK_INTERVALL = 1000UL;
// UART-Puffer
char uartBuf[32];
uint8_t uartBufIdx = 0;

// Funktionsprototypen
void ladeCredentials();
void handle_get_time();
void sende_zeit();



void setup() {
  // Serielle Schnittstelle für Debugging
  Serial.begin(115200);
  meineUART.begin(115200, SERIAL_8N1, 15, 2);

  // Begrüßung
  Serial.println("Good morning Vietnam!!");

  // WLAN initialisieren
  WiFi.mode(WIFI_STA);

  //
  ladeCredentials();

  // NTP initialisieren
  configTime(0, 0, "pool.ntp.org");

  Serial.println("Init abgeschlossen");
}

void loop() {

  unsigned long jetzt = millis();

  switch (aktuellerZustand) {

    // ---------------------------------------------------
    case STARTCONNECTION:
      // Verbindung zum WLAN herstellen
      Serial.print("[STARTCONNECTION] Verbinde mit ");
      Serial.println(wlanSsid);
      WiFi.begin(wlanSsid, wlanPassword);
      versuchsStart = jetzt;
      aktuellerZustand = REQUESTINGIP;
      break;

    // ---------------------------------------------------
    case REQUESTINGIP:
      // Warten auf IP-Adresse
      if (WiFi.status() == WL_CONNECTED) {
        Serial.print("[REQUESTINGIP] Verbunden! IP: ");
        Serial.println(WiFi.localIP());
        fehlerZaehler = 0;
        aktuellerZustand = CONNECTED;
      }
      // Timeout prüfen
      else if (jetzt - versuchsStart > VERBINDUNGS_TIMEOUT) {
        Serial.println("[REQUESTINGIP] Timeout.");
        WiFi.disconnect(true);
        letzterVersuch = jetzt;
        aktuellerZustand = DISCONNECTED;
      }
      break;

    // ---------------------------------------------------
    case CONNECTED:
      handle_get_time();
      if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[CONNECTED] Verbindung verloren!");
        letzterVersuch = jetzt;
        aktuellerZustand = DISCONNECTED;
      }
      break;

    // ---------------------------------------------------
    case DISCONNECTED:
      // Warten auf Pause, dann neuer Verbindungsversuch
      if (jetzt - letzterVersuch > RETRY_PAUSE) {
        fehlerZaehler++;
        Serial.print("[DISCONNECTED] Neuer Versuch #");
        Serial.println(fehlerZaehler);
        aktuellerZustand = STARTCONNECTION;
      }
      break;
  }  // schließt switch
}



//===================================================================
//Funktionen


// Lade WLAN-Credentials aus NVS oder Eingabe über Serial
void ladeCredentials() {
  prefs.begin("wlan", true);  // true = read-only
  String s = prefs.getString("ssid", "");
  String p = prefs.getString("pass", "");
  prefs.end();

  if (s.length() == 0) {
    // Erster Start: SSID und Passwort über Serial eingeben
    Serial.println("Erster Start — SSID eingeben:");
    while (Serial.available() == 0) delay(10);
    s = Serial.readStringUntil('\n');
    s.trim();

    // Passwort eingeben
    Serial.println("Passwort eingeben:");
    while (Serial.available() == 0) delay(10);
    p = Serial.readStringUntil('\n');
    p.trim();
    // Speichern in NVS
    prefs.begin("wlan", false);  // false = schreiben
    prefs.putString("ssid", s);
    prefs.putString("pass", p);
    prefs.end();
    Serial.println("Gespeichert.");
  }

  // Credentials erfolgreich geladen
  else {
    Serial.println("Credentials aus NVS geladen.");
  }

  // Kopieren in char-Arrays
  s.toCharArray(wlanSsid, sizeof(wlanSsid));
  p.toCharArray(wlanPassword, sizeof(wlanPassword));
}

void handle_get_time() {
  // UART-Puffer auslesen
  while (meineUART.available() > 0) {

    // Ein Zeichen aus der UART lesen
    char c = meineUART.read();
    if (c == '\n' || c == '\r') {

      // Ende des Befehls erreicht
      if (uartBufIdx > 0) {

        // Nullterminator hinzufügen
        uartBuf[uartBufIdx] = '\0';

        // Prüfen, ob der Befehl "get time" empfangen wurde
        if (strcmp(uartBuf, "get time") == 0) {
          Serial.println("[UART] get time empfangen");
          sende_zeit();
        }
        uartBufIdx = 0;
      }

      // Zeilenumbruch ignorieren
      continue;
    }

    // Zeichen in den Puffer schreiben, wenn noch Platz ist
    if (uartBufIdx < sizeof(uartBuf) - 1) {
      uartBuf[uartBufIdx++] = c;
    }
  }
}

void sende_zeit() {

  // NTP-Synchronisierung erneut starten
  configTime(0, 0, "pool.ntp.org");

  Serial.println("[NTP] Synchronisierung gestartet");

  // Startzeit für das Timeout speichern
  unsigned long start = millis();
  time_t jetzt;

  // Auf eine gültige Zeit warten, maximal 5 Sekunden
  do {
    jetzt = time(nullptr);
    delay(100);
  } while (jetzt < 1000000000 && millis() - start < 5000);

  // Prüfen, ob eine gültige Zeit empfangen wurde
  if (jetzt < 1000000000) {
    Serial.println("[NTP] Keine gültige Zeit empfangen");
    meineUART.println("ERR NO_TIME");
    return;
  }

  // Aktuellen Unix-Timestamp über UART senden
  meineUART.println((long)jetzt);

  // Zeit zur Kontrolle auf dem Serial Monitor ausgeben
  Serial.print("[NTP] Zeit gesendet: ");
  Serial.println((long)jetzt);
}
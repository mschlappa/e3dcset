# Versionshistorie

[Übersicht](../README.md) · [Migrationsanleitung](MIGRATION.md)

## 4.0.0 · 19. Dezember 2026

Beim Umstieg von [v3.0.0](https://github.com/mschlappa/e3dcset/tree/v3.0.0) gelten die [Hinweise zur Migration](MIGRATION.md).

### Einrichtung und Fehlerbehandlung

- `make setup` erstellt eine private Erstinstallation. Ein bestehender Zielordner bleibt unangetastet.
- Die optionale Einstellung [`MAX_RESERVE`](CONFIGURATION.md#tippfehler-bei-der-notstromreserve-abfangen) begrenzt `-E` in Wh. Bestehende Dateien brauchen keinen neuen Eintrag.
- Bei verzögerter Übernahme der Leistungsgrenzen prüft e3dcset den Zustand bis zu dreimal. Stellbefehle werden dabei einmal gesendet.
- Fehler bei Feldwerten nennen den betroffenen Konfigurationsschlüssel. Bei unterbrochenem Empfang bleibt das bisherige Zeitlimit bestehen. Die Ausgabe von Millisekunden-Zeitstempeln prüft die Umwandlung in Ortszeit.

### Vor dem Update

- Die Vorlage heißt `e3dcset.config.example`. Eine vorhandene `e3dcset.config` vor dem Update außerhalb des Checkouts sichern. Das Programm verwendet den bisherigen Dateinamen oder den über `-p` angegebenen Pfad.
- Die drei Umgebungsvariablen für die Anmeldung haben wie in v3.0.0 einzeln Vorrang vor den Werten in der Datei. Leere Variablen verwenden den Dateiwert.
- Ungültige Eingaben, doppelte Optionen und fehlende oder abweichende Bestätigungen führen zu einem Fehlerstatus. Skripte sollten den Exit-Code prüfen, bevor sie die Ausgabe auswerten.
- Die C++-Quellen und Header liegen im Projektstamm. Der Code für Argumente, Konfiguration und Kalender liegt in `Input.cpp`, die JSON-Ausgabe in `JsonOutput.cpp`. Eigene Builds und eingebundene RSCP-Komponenten neu kompilieren.

### Tags und Geräteabfragen

- Die [Tag-Datei](TAGS.md) enthält 239 Einträge in zehn Gruppen. Neun Kennungen wurden berichtigt, acht bisher unlesbare EP-Einträge übernommen und 51 Einträge ergänzt. Übertrage eigene Namen beim [Update](MIGRATION.md#tag-datei-aktualisieren) in die neue Liste.
- `--check-tags` prüft Dateien ohne Geräteverbindung und nennt bei Fehlern die Zeilennummer. Für einfache Einzelabfragen lassen sich neue Kennungen ohne Neukompilieren ergänzen.
- `--channel` wählt AC-Phasen, PV-Strings, Temperaturfühler oder Zellblöcke aus. Die Zellspannungsliste zeigt drei Nachkommastellen. Bei Temperaturfeldern die gemeldete Sensorzahl beachten.
- Die JSON-Schlüssel der Modulabfrage bleiben bei umbenannten Tags stabil. Bei `EMS_GET_SYS_SPECS` können einzelne nicht verfügbare Zahlenfelder als Fehler mit `null` erscheinen, während andere Werte lesbar bleiben.

### Messwerte und Steuerung

- Die feste Pause nach der Anmeldung entfällt. Modulabfragen prüfen Batterie- und Zellblockindizes getrennt und verarbeiten auch Int32-Indizes. Die JSON-Ausgabe erscheint nach dem letzten bestätigten Zellblock.
- Kalendergrenzen berücksichtigen Schaltjahre und Zeitumstellungen. Der letzte Messpunkt darf genau an der Grenze liegen. `--raw` behält Unix-Sekunden bei. Hinzu kommen `--raw-unix` als Alias und `--raw-local` für lokale Uhrzeiten.
- `-i` ist ein Alias für `-b`. `-l 0` zeigt die Kategorien, `-l 9` die SYS-Tags. `--info -j` liefert ein einzelnes JSON-Dokument.
- Die Nachtladung unterstützt kombinierte Befehle für Entladegrenze oder Automatik und Reserve. Die Bestätigungen werden einzeln geprüft. Nach fehlender Antwort erfolgt keine automatische Wiederholung.
- Die Verwaltung von RSCP-Frames, Längenprüfungen, CRC32 und die Verarbeitung geteilter Antworten wurden überarbeitet. Hinzu kommen Offline-Tests und Sanitizer.

## [3.0.0](https://github.com/mschlappa/e3dcset/tree/v3.0.0) · 11. Februar 2026

Der Git-Stand `c90bfc9` führte die modulare Quellstruktur, Tests und CI zusammen. Mit diesem Stand waren unter anderem die JSON-Ausgabe, `--info`, `--watch`, die Geräteauswahl über `-b`, der CSV-Export mit `--raw` und die Anmeldung per Umgebungsvariablen verfügbar.

## Frühere Versionen

Die folgenden Einträge dokumentieren frühere Entwicklungsstände. Für aktuelle Optionen und die unterstützten Umgebungsvariablen gelten die [Befehlsreferenz](CLI.md) und die [Konfiguration](CONFIGURATION.md).

## [2.2] – 2026-02-10

### Neue Features

#### Environment-Variablen-Support
- **Credentials via Environment-Variablen** übertragbar:
  - `E3DC_USER` – Portal-Benutzername
  - `E3DC_PASSWORD` – Portal-Passwort
  - `E3DC_AES_PASSWORD` – RSCP-Passwort
- Environment-Variablen **überschreiben** Config-Datei-Werte
- Nützlich für Docker, CI/CD, Kubernetes Secrets

#### JSON-Output-Modus
- **`-j` / `--json` Flag** für strukturierte Datenausgabe
- Funktioniert mit:
  - Tag-Abfragen (`-r`)
  - Modul-Dump (`-m`)
  - Historie-Abfragen (`-H`)
- **Format:**
  ```json
  {"tag":"EMS_BAT_SOC","hex":"0x01000008","value":85,"unit":"%"}
  ```
- Ideal für Skriptierung mit `jq`

#### Watch-Mode
- **`-w` / `--watch` Flag** für kontinuierliche Überwachung
- **`--interval <sekunden>` Option** zum Setzen des Intervalls (Standard: 5s)
- Strg+C zum sauberen Beenden
- **Beispiel:**
  ```bash
  ./e3dcset -w --interval 10 -r EMS_BAT_SOC
  ```

---

### Code-Verbesserungen

#### Modulare Code-Struktur
- **Aufgeteilt in separate Module:**
  - `config.cpp/.h` – Config-Parsing, Validierung
  - `rscp_handler.cpp/.h` – RSCP Request/Response
  - `output.cpp/.h` – Output-Formatierung (Text, JSON)
  - `history.cpp/.h` – Historie-Daten, Timestamps
- Bessere Wartbarkeit und Testbarkeit
- Klare Verantwortlichkeiten

#### Automatisches Dependency-Tracking
- **Makefile generiert `.d` Dependency-Files**
- Header-Änderungen triggern automatisch Rebuild betroffener Dateien
- Kein manuelles `make clean` mehr nötig
- Best-Practice für C/C++-Projekte

#### Unit-Tests
- **Test-Framework implementiert** (`tests/test_framework.h`)
- **Tests für kritische Funktionen:**
  - Config-Parsing (Integer, String, Validierung)
  - String-Handling (`safe_strdup`, Bounds-Checking)
  - Input-Validation (Datum, Leistung, Energie)
- **`make test` Target** zum Ausführen aller Tests
- CI-ready (GitHub Actions)

---

### Fehlerbehandlung & Stabilität

#### Verbesserte Config-Validierung
- **Pflichtfelder werden geprüft** nach Laden:
  - `server_ip`, `e3dc_user`, `e3dc_password`, `aes_password`
- **Klare Fehlermeldungen** bei fehlenden Werten
- **Hinweise auf Environment-Variablen** als Alternative
- Exit mit sinnvollem Error-Code

#### Null-Pointer-Checks
- **`safe_strdup()` mit Allocation-Check**
  - Prüft `malloc()` Rückgabewert
  - Exit mit Fehlermeldung bei OOM
- **`localtime_r` Null-Check** bei Timestamp-Konvertierung
- Robuster gegen ungültige Eingaben

#### DCB-Loop-Protection
- **Maximale 3 Retries** beim Abfragen von DCB-Daten
- Verhindert Endlosschleifen bei Kommunikationsproblemen
- Graceful Exit mit Fehlermeldung

#### Socket-Timeout erhöht
- **Receive-Timeout: 3s → 10s**
- Verhindert Timeouts bei History-Queries (große Datenmengen)
- Besonders wichtig für `year`-Abfragen
- Konfigurierbar via `timeout_seconds` in Config

#### Timestamp-Validierung
- **Range-Check für Timestamps** (1970-2100)
- Fallback bei ungültigen Werten
- Warnung bei Out-of-Range-Daten
- Verhindert Abstürze durch korrupte History-Daten

---

### Plattform-Support

#### macOS-Kompatibilität
- **Header-Fixes:**
  - `malloc.h` → `stdlib.h` (via `#ifdef __APPLE__`)
  - Timestamp-Handling angepasst für macOS
- **Erfolgreich getestet auf:**
  - Apple Silicon (M1/M2)
  - Intel-based Macs
- Build "out of the box" ohne Patches

#### Linux-Optimierungen
- Verbesserte Socket-Handling
- Timeout-Konfiguration flexibler

---

### Dokumentation

- Umfangreiche Inline-Kommentare
- Verbesserte `README.md` mit Beispielen
- Hinweise auf Environment-Variablen
- Fehlerbehebungs-Sektion erweitert

---

## [2.1] – 2025-11-21

### Neue Features

#### Batterie-Gesundheitsüberwachung
- **`BAT_REQ_*` Tags** für detaillierte Batterie-Info:
  - `BAT_REQ_RSOC` – Relativer SOC (Portal-Anzeige, 0-100%)
  - `BAT_REQ_ASOC` – State of Health (Batterie-Gesundheit, %)
  - `BAT_REQ_CHARGE_CYCLES` – Anzahl Ladezyklen
  - `BAT_REQ_CURRENT` – Batterie-Strom (Ampere)
  - `BAT_REQ_MODULE_VOLTAGE` – Modulspannung (Volt)
- Automatisches `BAT_REQ_DATA` Container-Handling

#### Multi-Batterie-Support
- **`-b <index>` Flag** zum Auswählen von Batterie-/PVI-Modulen (ehemals `-i`)
- Unterstützt Systeme mit mehreren Batterie-Modulen und PV-Wechselrichtern
- **Beispiel:**
  ```bash
  ./e3dcset -r BAT_REQ_RSOC -b 1  # Zweites Modul
  ```

#### Modul-Info Dump
- **`-m <index>` Flag** zeigt **alle Werte** eines Batterie-Moduls
- **Inkl. ALLE DCB-Zellblöcke:**
  - State of Health (SOH) pro DCB
  - Ladezyklen pro DCB
  - Strom/Spannung pro DCB
  - Kapazitätsdaten pro DCB
- Ermöglicht Überwachung einzelner Zellblöcke
- Nützlich für Systeme mit unterschiedlich alten DCB-Modulen

#### Notstromreserve setzen
- **`-E <wh>` Flag** zum Setzen der Notstromreserve
- Workaround für Netzladung (zuverlässiger als `-e`)
- E3DC lädt automatisch aus Netz bis Reserve erreicht
- **Beispiel:**
  ```bash
  ./e3dcset -E 3000  # 3000 Wh Reserve
  ./e3dcset -E 0     # Reserve deaktivieren
  ```

---

### Verbesserungen

- Erweiterte Tag-Definitionen in `e3dcset.tags`
- Bessere Fehlerausgaben bei ungültigen Tags
- Dokumentation für Batterie-Features erweitert

---

## [2.0] – 2025-11-15

### Neue Features

#### Historische Datenanalyse
- **`-H <typ>` Flag** für aggregierte Energiedaten:
  - `day` – 24 Stunden (15-Minuten-Intervalle)
  - `week` – 7 Tage (1-Stunden-Intervalle)
  - `month` – 30 Tage (Tages-Intervalle)
  - `year` – 365 Tage (Wochen-Intervalle)
- **`-D <datum>` Flag** zum Angeben eines Datums (YYYY-MM-DD oder 'today')
- **Ausgabe:**
  - PV-Produktion (kWh)
  - Batterie geladen/entladen (kWh)
  - Netzbezug/Einspeisung (kWh)
  - Hausverbrauch (kWh)
  - Autarkie (%)
  - Eigenverbrauch (%)

#### Dynamisches Tag-Management
- **Tag-Definitionen aus externer Datei** (`e3dcset.tags`)
- **`-t <pfad>` Flag** für custom Tags-Datei
- **`-l [kategorie]` Flag** zum Auflisten verfügbarer Tags
- **Kategorien:**
  - 1 = EMS (Energiemanagementsystem)
  - 2 = BAT (Batterie)
  - 3 = PVI (PV-Wechselrichter)
  - 4 = PM (Leistungsmesser)
  - 5 = WB (Wallbox)
  - 6 = DCDC (DC/DC-Wandler)
  - 7 = INFO (Systeminformationen)
  - 8 = DB (Datenbank / Historie)
- **Interpretationen:** Numerische Werte können als Text interpretiert werden
- **Keine Neukompilierung** für neue Tags nötig

#### Quiet-Mode
- **`-q` Flag** gibt nur den **Wert** aus (ohne Formatierung)
- Ideal für Skriptierung und Automatisierung
- **Beispiel:**
  ```bash
  SOC=$(./e3dcset -r EMS_BAT_SOC -q)
  echo "Batterie: ${SOC}%"
  ```

---

### Verbesserungen

- REQUEST/RESPONSE-Tag-Validierung (nur REQUEST-Tags erlaubt)
- Automatische Sampling-Optimierung für History-Queries
- Verbesserte Fehlerbehandlung bei ungültigen Datums-Formaten

---

## [1.0] – 2024-10-01

### Initiales Release

#### Leistungsmanagement
- **`-c <watt>` Flag** – Batterie-Ladeleistung setzen
- **`-d <watt>` Flag** – Maximale Batterie-Entladeleistung in Watt setzen
- **`-e <wh>` Flag** – Manuelles Laden mit Energiemenge (0 = stoppen)
- **`-a` Flag** – Automatisches Leistungsmanagement aktivieren

#### Datenabfragen
- **`-r <tag>` Flag** – RSCP-Tag-Wert abfragen
  - Unterstützt Tag-Namen (z.B. `EMS_BAT_SOC`)
  - Unterstützt Hex-Werte (z.B. `0x01000008`)
- **Basis-Tags:** EMS_POWER_PV, EMS_BAT_SOC, EMS_MODE, etc.

#### Konfiguration
- **`-p <pfad>` Flag** – Custom Config-Pfad
- **Config-Format:**
  - `server_ip` – E3DC IP-Adresse
  - `server_port` – RSCP Port (Standard: 5033)
  - `e3dc_user` – Portal-Benutzername
  - `e3dc_password` – Portal-Passwort
  - `aes_password` – RSCP-Passwort
  - `debug` – Debug-Modus (0/1)

#### Sicherheit
- **AES-256-Verschlüsselung** für RSCP-Kommunikation
- **TCP-Socket-Verbindung** zum E3DC-System
- Authentifizierung via Portal-Credentials

# e3dcset mit EnergyLink verwenden

[Übersicht](../README.md) · [Befehle](CLI.md) · [Umstieg und Rückkehr](MIGRATION.md)

EnergyLink startet `e3dcset` als Prozess. Die Historie erhält es als JSON. Die Konsole kann CSV abrufen. Für die Steuerung zählt der Exit-Code. Wer `e3dcset` allein verwendet, braucht EnergyLink weder für den Build noch für den Betrieb.

## Verbindung prüfen

Im Präfix von EnergyLink sollten alle drei Pfade absolut sein. So funktioniert derselbe Aufruf auch aus dem Arbeitsverzeichnis des Dienstes. Beispiel für eine Installation in `/opt/e3dc`

```text
/opt/e3dc/e3dcset -p /opt/e3dc/e3dcset.config -t /opt/e3dc/e3dcset.tags
```

Der Dienstbenutzer benötigt Ausführungsrechte für das Programm und Leserechte für beide Dateien. Das folgende Beispiel liest als erster Funktionstest eine Tagesbilanz. Das Datum muss im Speicher des Geräts liegen.

```sh
/opt/e3dc/e3dcset -p /opt/e3dc/e3dcset.config -t /opt/e3dc/e3dcset.tags \
  -H day -D 2026-12-16 -j
```

## Historie

EnergyLink setzt für `-H` einen der Werte `day`, `week`, `month` oder `year` ein. Ohne `-D` gilt der laufende Zeitraum. Die Ausgabe für einen abgeschlossenen Tag sieht im Simulator so aus.

```json
{
  "type": "Tag",
  "start_date": "16.12.2026",
  "end_date": "16.12.2026",
  "interval": "15 Minuten",
  "pv_production_kwh": 3.76,
  "battery_charge_kwh": 7.61,
  "battery_discharge_kwh": 7.02,
  "grid_import_kwh": 27.09,
  "grid_export_kwh": 0.14,
  "consumption_kwh": 28.18,
  "autarky_percent": 3.85
}
```

- Die Abfrage erwartet `YYYY-MM-DD`, die Antwort liefert `TT.MM.JJJJ`. `type` und `interval` sind deutschsprachige Texte.
- Alle sechs Energiewerte sind Zahlen in kWh. `autarky_percent` erscheint nur bei einem positiven Wert. Eine fehlende Gesamtantwort führt zu Exit-Code 1.
- Für Einzelwerte in der Konsole dient `-H day --raw`. Die Zeitstempel sind Unix-Sekunden. `--watch` ist für eine interaktive Sitzung vorgesehen.

## Nachtladung

**Diese Aufrufe ändern Geräteeinstellungen.** Die Tabelle zeigt die Testkonfiguration. Wähle die Reserve passend zur eigenen Anlage und zur gewünschten Notstromversorgung. 4.000 Wh sind ein fester Beispielwert. Das Programm ermittelt den früheren Wert nicht automatisch.

| Aktion | Argumente nach dem Präfix | Angeforderte Einstellung |
|---|---|---|
| Entladung sperren | `-d 0` | Maximal 0 W Entladeleistung |
| Leistungsautomatik aktivieren | `-a` | Automatische Leistungsgrenzen |
| Nachtladung mit angehobener Reserve beginnen | `-d 0 -E 10000` | Entladegrenze 0 W und Reserve 10.000 Wh |
| Nachtladung beenden | `-a -E 4000` | Automatik und Reserve 4.000 Wh |

`MIN_LEISTUNG = 0` ist Voraussetzung für `-d 0`. Ob der Speicher aus dem Netz lädt, hängt von Anlagenzustand und Gerätekonfiguration ab. Eine höhere Reserve allein garantiert keinen Ladestrom.

Bei kombinierten Befehlen übermittelt der Client beide Einstellungen gemeinsam. Er wartet auf die Bestätigungen für Leistung und Reserve. Die Rückmeldung zur Reserve darf höchstens 0,5 Wh abweichen. Beide Bestätigungen können in getrennten Antworten eintreffen.

**Bei Timeout oder Fehler** zuerst die Leistungsgrenze, den Automatikmodus und die Reserve am Gerät prüfen. Ein Teil des Auftrags kann bereits wirksam sein. Der Client sendet den Stellbefehl nur einmal. Auch ein erfolgreicher Prozess ersetzt keine unabhängige Kontrolle am Gerät.

## Integration ohne Anlage testen

Voraussetzungen sind ein separater EnergyLink-Checkout, Node.js und die dort installierte Abhängigkeit `esbuild`. Standardpfad ist `../EnergyLink`.

```sh
make test-energylink
# Alternativ bei abweichendem Pfad
make test-energylink ENERGYLINK_DIR=/pfad/zu/EnergyLink
```

[Der Integrationstest](../tests/check_energylink.cjs) lädt die Routen, den Client und das Gateway aus EnergyLink. Er ersetzt Uhr, Speicher und Archiv und startet die CLI mit simuliertem Socket. Er prüft alle vier Zeiträume mit und ohne Datum, die CSV-Ausgabe, HTTP 503 bei fehlgeschlagener Historie, die Steuerfunktionen und fehlende Teilbestätigungen.

Am S10 wurden Lesezugriffe geprüft. Die Bestätigungen der kombinierten Stellbefehle sind mit dem Simulator geprüft. Vor der ersten automatischen Nachtladung empfiehlt sich ein beobachteter Start und Stopp mit Kontrolle beider Einstellungen am Gerät.

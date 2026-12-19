# e3dcset in Skripten verwenden

[Start](../README.md) · [Befehle](CLI.md) · [Konfiguration](CONFIGURATION.md)

Ein einmaliger Aufruf schreibt sein Ergebnis auf die Standardausgabe (stdout). Diagnosemeldungen und Warnungen gehen an stderr. Werte erst nach erfolgreichem Abschluss verarbeiten. Bei `--watch` ist jede ausgegebene Zeile ein eigener Messzeitpunkt.

## Ladestand aus einem beliebigen Ordner lesen

Setze für ein Skript die Pfade zum Programm, zur Konfiguration und zur Tag-Datei explizit. Das folgende Beispiel setzt die [Standardinstallation](../README.md#schnellstart) voraus. Für einen Dienst muss der Pfad zum Benutzer passen, unter dem der Dienst läuft.

```sh
ziel="$HOME/.local/share/e3dcset"
if soc=$("$ziel/e3dcset" -p "$ziel/e3dcset.config" -t "$ziel/e3dcset.tags" -r EMS_BAT_SOC -q)
then
    printf 'Ladestand %s %%\n' "$soc"
else
    echo 'Ladestand konnte nicht gelesen werden.' >&2
    exit 1
fi
```

Der Exit-Code ist bei einem erfolgreichen Aufruf 0. Bei einem Fehler kann bereits ein Teil der Ausgabe vorliegen. Verwende dann keinen Ersatzwert wie 0 für die weitere Steuerung. Eine Ausnahme mit expliziter Warnung ist die [Teilantwort bei Systemspezifikationen](CLI.md#teilantwort-bei-systemspezifikationen).

## JSON verarbeiten

Für Skripte genügt bei einem einzelnen Zahlenwert häufig `-q`. Wenn du zusätzliche Informationen wie den Typ oder die Einheit brauchst, verwende `-j`. Die JSON-Struktur hängt von der Abfrage ab.

| Aufruf im Installationsordner | Form des Ergebnisses |
|---|---|
| `./e3dcset -r EMS_POWER_PV -j` | Objekt mit `value`, `unit`, `name` und numerischer Antwortkennung `tag` |
| `./e3dcset -r EMS_BAT_SOC -j` | Objekt mit `value`, `type`, `tag` und ggf. `description` |
| `./e3dcset -r BAT_REQ_ASOC -b 0 -j` | Zahl |
| `./e3dcset -m 0 -j` | Objekt mit den Zellblöcken unter `data.dcbs` |
| `./e3dcset -r BAT_REQ_DCB_ALL_CELL_VOLTAGES -b 0 --channel 0 -j` | Liste von Feldern. Jedes Element hat einen eigenen `value`. |

Bei Containern bleiben Reihenfolge und mehrfach auftretende Kennungen erhalten. Für Zelltemperaturen die [gemeldete Sensorzahl](TAGS.md#zelllisten-verstehen) berücksichtigen.

## Historie

`-H day`, `-H week`, `-H month` und `-H year` wählen den Zeitraum. Ohne `-D` gilt der laufende Zeitraum. Die folgende Tagesbilanz stammt aus dem Simulator.

```sh
./e3dcset -H day -D 2026-12-16 -j
```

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

Die Abfrage verwendet `YYYY-MM-DD`, die Antwort `TT.MM.JJJJ`. Die sechs Energiewerte sind Zahlen in kWh. `autarky_percent` erscheint nur bei einem positiven Wert. Eine fehlende Gesamtantwort führt zu Exit-Code 1.

## CSV exportieren

```sh
./e3dcset -H day --raw-unix
./e3dcset -H day --raw-local
```

`--raw` und `--raw-unix` liefern Unix-Sekunden. `--raw-local` liefert die Ortszeit des ausführenden Rechners. Für die Kombination mehrerer Tage auf doppelte Grenzpunkte achten. Die [CSV-Referenz](CLI.md#csv) erläutert Spaltennamen, Zeitzonen und fehlende Felder.

## Stellbefehle automatisieren

**Diese Optionen verändern die Anlage.** Prüfe zuerst die [zulässigen Kombinationen und Grenzwerte](CLI.md#einstellungen-ändern). Die Einstellung einer höheren Reserve allein garantiert keine Ladung aus dem Netz. Sichere die bisherigen Einstellungen, bevor du sie änderst.

Leistungsgrenze und Notstromreserve haben eigene Bestätigungen. Bei einem kombinierten Auftrag kann bereits eine Einstellung wirksam sein, während die andere Bestätigung fehlt. Prüfe bei Timeout oder Fehler den tatsächlichen Zustand am Gerät, bevor du einen Auftrag wiederholst. Eine Wiederholung erfolgt durch die CLI nicht automatisch.

Beim Setzen der Leistungsgrenzen kann die unmittelbare Antwort noch frühere Werte enthalten. Nach einer vollständigen Quittung wartet e3dcset zwei Sekunden und prüft den Betriebsmodus und die angeforderten Wattwerte mit einer Leseabfrage in derselben Verbindung. Auch bei Status 1 für eine Leistungsgrenze prüft e3dcset per Rücklesen, ob der angeforderte Wert exakt übernommen wurde. Weicht der Modus oder ein Wattwert in einer vollständigen, gültigen Antwort noch ab, liest e3dcset die Leistungsgrenzen bis zu zweimal im Abstand von je einer Sekunde erneut. Stimmen die Werte beim dritten Lesen immer noch nicht, endet der Aufruf mit einem Fehler. Eine Ablehnung, ein fehlendes oder ungültiges Feld oder ein Verbindungsfehler beendet die Prüfung sofort. Der Stellbefehl wird dabei genau einmal gesendet, auch bei Kombinationen mit `-e` oder `-E`. Die Bestätigung der Reserve bleibt unabhängig davon erforderlich.

Zum separaten Nachlesen eignen sich `-r EMS_GET_POWER_SETTINGS -j` und `-r EP_REQ_EP_RESERVE -j`. Die bestätigten Einstellungen allein belegen keinen Energiefluss.

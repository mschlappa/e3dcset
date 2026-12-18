# e3dcset auf der Kommandozeile

[Übersicht](../README.md) · [EnergyLink](ENERGYLINK.md) · [Umstieg](MIGRATION.md)

Ein Aufruf hat genau eine Aufgabe. Die CLI trennt Messabfragen und explizite Steuerbefehle. Bei eigenen Kennungen muss der Anwender die RSCP-Funktion vor dem Einsatz prüfen. Doppelte Optionen, unzulässige Kombinationen und ungültige Zahlen führen vor dem Verbindungsaufbau zu einem Fehler.

## Hilfe und Dateien

| Option | Wirkung |
|---|---|
| `-h`, `--help` | Hilfe ausgeben und beenden |
| `-p DATEI` | Konfiguration wählen. Standard ist `e3dcset.config` |
| `-t DATEI` | Tag-Definitionen wählen. Standard ist `e3dcset.tags` |
| `--check-tags` | Tag-Datei lokal auf Syntax und doppelte Namen prüfen. Nur mit `-t` kombinierbar |
| `-l [NUMMER]` | Tags lokal auflisten. Ohne Nummer oder mit `0` erscheint die Übersicht |

Relative Pfade beziehen sich auf das aktuelle Arbeitsverzeichnis. `-l` funktioniert ohne Geräteverbindung und ohne Anmeldedaten.

| 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|
| EMS | BAT | PVI | PM | WB | DCDC | INFO | DB | SYS | EP |

## Messwerte lesen

```sh
./e3dcset -l 2
./e3dcset -r EMS_BAT_SOC -q
./e3dcset -r 0x01000008 -j
./e3dcset -r BAT_REQ_ASOC -b 0 -j
./e3dcset -r PVI_ON_GRID -i 0 -q
./e3dcset -m 0 -j
./e3dcset --info -j
./e3dcset -r EMS_POWER_PV --watch --interval 10 -j
```

| Option | Bedeutung |
|---|---|
| `-r TAG` | Einen Request-Tag lesen. Name, Dezimalzahl oder Hexwert mit `0x` sind möglich. Response-Tags werden abgewiesen. |
| `-b N`, `-i N` | Geräteindex für BAT, PVI, PM, DCDC oder WB (WB maximal 255) mit `-r`. Standard ist 0. Nur eine der beiden Schreibweisen verwenden. |
| `--channel N` | Zusätzlicher Index ab 0 für die gekennzeichneten PVI-Werte (Phase, String oder Sensor, maximal 255) und BAT-Zelllisten (Block, maximal 65535). |
| `-m N` | Batteriemodul mit allen gemeldeten Zellblöcken lesen. Der Index steht direkt hinter `-m`. |
| `--info` | Seriennummer, Produktionsdatum und Softwareversion abfragen. |
| `-q` | Nur den Messwert ausgeben. Gilt für `-r`. |
| `-j` | JSON für `-r`, `-m`, `--info` oder `-H` ausgeben. Schließt `-q` und die CSV-Optionen aus. |
| `-w`, `--watch` | Einzelabfrage mit `-r` wiederholen. Mit Strg+C beenden. |
| `--interval N` | Bei `--watch` nach jeder Antwort N Sekunden warten. Standard 5, mindestens 1. |

Modul- und Geräteindizes beginnen bei 0. Die CLI akzeptiert ganze Zahlen bis 65535. Welche Indizes vorhanden sind, bestimmt das Gerät. System- und Modulantworten können Gerätekennungen enthalten.

### JSON auswerten

Die Form hängt von der Abfrage ab. `-r EMS_POWER_PV -j` liefert im Simulator dieses Objekt.

```json
{"tag":25165825,"name":"EMS_POWER_PV","value":420,"unit":"W"}
```

`tag` ist hier die numerische Antwortkennung. Andere Messwerte wie `EMS_BAT_SOC` enthalten `type` und gegebenenfalls `description`. `BAT_REQ_ASOC` liefert direkt eine Zahl. `-m 0 -j` sammelt die Zellblöcke unter `data.dcbs`. Bei `--watch -j` erscheint pro erfolgreicher Abfrage eine Zeile. Die [Historienantwort](ENERGYLINK.md#historie) hat eigene Felder.

## Historie

```sh
./e3dcset -H day
./e3dcset -H week -D 2026-12-16 -j
./e3dcset -H month -D 2026-11-01 --raw
./e3dcset -H year -D 2024-06-01
```

`-H` wählt den Zeitraum. `-D YYYY-MM-DD` wählt ein Datum innerhalb des gewünschten Zeitraums. Ohne Datum oder mit `-D today` gilt das lokale Tagesdatum des ausführenden Rechners. Ohne Formatoption erscheint eine lesbare Zusammenfassung.

| Argument | Kalendergrenzen | Angefragtes Intervall |
|---|---|---|
| `day` | Mitternacht bis zur nächsten Mitternacht | 15 Minuten |
| `week` | Montag bis zum nächsten Montag | 1 Stunde |
| `month` | Monatsanfang bis zum nächsten Monatsanfang | 24 Stunden |
| `year` | Jahresanfang bis zum nächsten Jahresanfang | 7 Tage |

### CSV

`--raw` und `--raw-unix` liefern Unix-Sekunden. `--raw-local` liefert `YYYY-MM-DD HH:MM`. Bei der Zeitumstellung im Herbst kann eine lokale Uhrzeit zweimal vorkommen. Pro Aufruf ist nur ein CSV-Format zulässig.

```text
timestamp,pv_wh,bat_in_wh,bat_out_wh,grid_in_wh,grid_out_wh,consumption_wh
```

Der Zeitstempel ergibt sich aus dem Startzeitpunkt und der laufenden Nummer des Intervalls. Ein Messpunkt genau am Ende des Zeitraums ist zulässig. Ein vollständiger 24-Stunden-Tag kann so 97 Zeitpunkte für 96 Intervalle enthalten. Am S10 waren es an den Zeitumstellungstagen 93 beziehungsweise 101. Beim Verbinden mehrerer Tage auf doppelte Grenzpunkte achten.

Die Spaltennamen stammen aus früheren Versionen. Fehlende Felder erscheinen als 0. Bei drei Tagesabfragen eines S10 entsprach die Summe der Viertelstundenwerte geteilt durch 4000 der Tagesenergie in kWh. Das passt zu mittleren Leistungen in Watt. `grid_in_wh` entsprach dabei der Einspeisung und `grid_out_wh` dem Netzbezug. Für verlässliche Summen die JSON-Bilanz verwenden. Die Zuordnung für weitere Geräte und Intervalle sowie die Behandlung möglicher Lücken im Datenstrom sind offen.

## Einstellungen ändern

**Diese Optionen wirken auf das Gerät.** Leistungsgrenzen in Watt und Energiemengen in Wattstunden sind verschiedene Größen. Eine höhere Ladegrenze startet für sich genommen keine Ladung.

| Option | Wirkung |
|---|---|
| `-c W` | Maximale Ladeleistung setzen |
| `-d W` | Maximale Entladeleistung setzen. `-d 0` fordert eine Entladegrenze von 0 W an. |
| `-a` | Automatisches Leistungsmanagement aktivieren |
| `-e Wh` | Manuelles Laden einer Energiemenge anfordern. `-e 0` fordert den Stopp an. |
| `-E Wh` | Notstromreserve setzen. `-E 0` setzt sie auf 0 Wh. |

- `-c`, `-d` und `-e` akzeptieren ganze Zahlen innerhalb der konfigurierten Grenzen. Sie lassen sich kombinieren. Beispiel für zwei Obergrenzen ist `-c 2400 -d 500`.
- `-a` schließt `-c` und `-d` auch bei 0 W aus.
- `-E` akzeptiert nichtnegative Werte mit optionalem Dezimalpunkt. Die Grenzen für `-e` gelten nur für die manuelle Ladung. Die Reserve muss zur Anlage passen.
- `-E` ist einzeln oder zusammen mit `-d` oder `-a` zulässig. Die [Nachtladung](ENERGYLINK.md#nachtladung) zeigt beide Kombinationen.

## Rückgabe und Fehlersuche

Exit-Code **0** bedeutet Erfolg. Bei Eingabe-, Anmelde-, Übertragungs- oder Gerätefehlern sowie fehlenden Bestätigungen liefert die CLI **1**. Diagnosen und Debugmeldungen gehen an stderr. Bei einem einmaligen Aufruf die Ausgabe erst nach erfolgreichem Abschluss verarbeiten.

```sh
if soc=$(./e3dcset -r EMS_BAT_SOC -q)
then
    printf 'Ladestand %s %%\n' "$soc"
else
    echo 'Ladestand konnte nicht gelesen werden.' >&2
    exit 1
fi
```

| Beobachtung | Nächster Schritt |
|---|---|
| Unbekannter Tag | Pfad zu `-t` prüfen und die passende Kategorie mit `-l` auflisten. |
| Konfiguration nicht lesbar | Arbeitsverzeichnis, `-p` und Leserechte des Dienstbenutzers prüfen. |
| Verbindung scheitert | Zieladresse, Port und RSCP-Freigabe am Gerät prüfen. |
| Historie fehlt | Ein abgeschlossenes Datum im verfügbaren Zeitraum wählen und Zeitzone prüfen. |
| Bestätigung fehlt | Vor einer Wiederholung den tatsächlichen Gerätezustand kontrollieren. Auch ein Teil des Auftrags kann wirksam sein. |

## Eigene Tags

Die [Tag-Datei](../e3dcset.tags) ordnet Namen und Beschreibungen den RSCP-Kennungen zu. Für eine einfache Anfrage ohne zusätzliche Parameter genügt ein Eintrag im passenden Abschnitt. Beispiel für einen zweiten Namen derselben PV-Leistung

```ini
[EMS]
MEINE_PV_LEISTUNG = 0x01000001 # PV-Leistung in Watt
```

Namen sind unabhängig von der Großschreibung eindeutig. Erlaubt sind Buchstaben von A bis Z, Ziffern, Punkt, Bindestrich und Unterstrich. Die erste Stelle darf keine Ziffer sein. Eine Kennung besteht aus `0x` und acht Hexziffern. Null ist ungültig. Im Abschnitt `[INTERPRETATIONS]` ordnet etwa `0x02000001:1 = Ja` einem Zahlenwert einen Text zu.

```sh
./e3dcset --check-tags -t meine.tags
./e3dcset -l 1 -t meine.tags
```

Beide Aufrufe funktionieren ohne Geräteverbindung und Zugangsdaten. Fehler nennen Datei und Zeile. Alte EP-Zeilen mit Doppelpunkten am Ende der bisherigen Datei erkennt die Prüfung als Fehler. Übernimm dafür den neuen Abschnitt `[EP]`. Die Modulabfrage `-m 0 -j` verwendet feste JSON-Feldnamen, auch wenn Tag-Namen geändert wurden. Sie ignoriert die Tag-Datei einschließlich eines expliziten `-t`-Pfads. Prüfe eine solche Datei separat mit `--check-tags`.

**Nur vertrauenswürdige Kennungen verwenden.** Die Dateiprüfung kann weder die Geräteunterstützung noch die Wirkung eines Befehls feststellen. Die Liste enthält auch Antworten, Parameter, Container und Steuerbefehle. Nie pauschal die ganze Liste mit `-r` senden. Komplexe Protokollabläufe wie `-m` und `-H` erfordern eigene Programmlogik.

Bei `-r PVI_AC_POWER -b 0 --channel 1` bezeichnet 0 den Wechselrichter und 1 die zweite Phase. Bei `-r BAT_REQ_DCB_ALL_CELL_VOLTAGES -b 0 --channel 1` ist 1 der zweite Zellblock. Kanalabfragen wurden im Simulator und stichprobenartig an einem S10 geprüft. Die Unterstützung hängt von Gerät und Firmware ab. Containerwerte erscheinen als geordnete Liste von Feldern. So bleiben mehrfach vorkommende Tags erhalten.

### Zelllisten auswerten

`BAT_REQ_DCB_ALL_CELL_VOLTAGES` gibt die Einzelspannungen in Volt mit drei Nachkommastellen aus. Das ist die Anzeigeauflösung. Die tatsächliche Messgenauigkeit hängt vom Gerät ab.

Bei `BAT_REQ_DCB_ALL_CELL_TEMPERATURES` kann die Firmware mehr Einträge als Temperatursensoren liefern. Die Liste enthält alle gemeldeten Felder in ihrer ursprünglichen Reihenfolge. Prüfe für den passenden Block die Sensorzahl `BAT_DCB_NR_SENSOR` in der Ausgabe von `-m 0 -j` für Modul 0. Meldet der Block zwei Sensoren, berücksichtige für die Temperaturauswertung nur die ersten beiden Einträge. Die Bedeutung weiterer Felder ist geräteabhängig.

### Teilantwort bei Systemspezifikationen

Bei `-r EMS_GET_SYS_SPECS -j` kann das Gerät einzelne Zahlenfelder mit RSCP-Code 6 als nicht verfügbar melden. Gibt es daneben verwertbare Werte, bleibt die Antwort lesbar. Das Programm gibt eine Warnung auf stderr aus und beendet den Abruf mit Exitcode 0. Das betroffene Feld enthält `"type":"error"`, `"code":6` und `"value":null`. Fehlen bei diesem Fehler alle verwertbaren Werte, endet die Abfrage mit Exitcode 1. Für andere Abfragen gilt diese Ausnahme nicht.

# Tags finden und ergänzen

[Start](../README.md) · [Befehle](CLI.md) · [Update](MIGRATION.md)

## Wer legt die Tags fest?

E3/DC definiert im RSCP-Protokoll die numerischen Kennungen (Tags) und ihre Bedeutung. Die Datei [`e3dcset.tags`](../e3dcset.tags) ordnet diesen Kennungen Namen zu, die du auf der Kommandozeile verwendest. Manche Namen sind in e3dcset kürzer als in den [RSCP-Definitionen](../RscpTags.h).

| Was möchtest du abfragen? | Name in e3dcset | RSCP-Name der Anfrage | Kennung der Anfrage |
|---|---|---|---|
| Ladestand in Prozent | `EMS_BAT_SOC` | `TAG_EMS_REQ_BAT_SOC` | `0x01000008` |
| PV-Leistung in Watt | `EMS_POWER_PV` | `TAG_EMS_REQ_POWER_PV` | `0x01000001` |
| Hausverbrauch in Watt | `EMS_POWER_HOME` | `TAG_EMS_REQ_POWER_HOME` | `0x01000003` |

`REQ` steht für *Request* (Anfrage). Die Antwort hat eine eigene Kennung. Für den Ladestand fragt e3dcset mit `0x01000008` an und erhält den Wert unter `0x01800008` zurück. Wenn du einen [eigenen Namen](#eigene-namen-verwenden) für diese Abfrage vergibst, verwende die Kennung der **Anfrage**.

Welche Werte tatsächlich verfügbar sind, hängt von der Anlage und ihrer Firmware ab.

## Was bedeuten die Kürzel?

In `EMS_BAT_SOC` steht `EMS` für das Energiemanagementsystem, `BAT` für die Batterie und `SOC` für den Ladestand (*State of Charge*). Das erste Kürzel hilft dir, in der Liste die passende Gruppe zu finden. Zum Beispiel steht `PVI` für den PV-Wechselrichter und `EP` für Notstrom.

## Die Liste durchsuchen

Diese Befehle lesen nur die lokale Datei. Die zweite Zeile zeigt die Batteriewerte, die dritte die Einträge des Wechselrichters.

```sh
./e3dcset -l
./e3dcset -l 2
./e3dcset -l 3
```

| Nr. | Gruppe | Inhalt | Beispiel zum Lesen |
|---:|---|---|---|
| 1 | EMS | Haus, PV, Netz und Speicher | `-r EMS_POWER_HOME` |
| 2 | BAT | Batterie und Zellblöcke | `-r BAT_REQ_DCB_COUNT` |
| 3 | PVI | Wechselrichter | `-r PVI_ON_GRID` |
| 4 | PM | Leistungsmesser | `-r PM_POWER_L1` |
| 5 | WB | Über RSCP angebundene Wallbox | `-r WB_STATUS` |
| 6 | DCDC | DC/DC-Wandler | `-r DCDC_I_BAT` |
| 7 | INFO | Systeminformationen | `-r INFO_SW_RELEASE` |
| 8 | DB | Historische Daten | `-H day` |
| 9 | SYS | Systemzustand | `-r SYS_REQ_IS_SYSTEM_REBOOTING` |
| 10 | EP | Notstrom und Inselbetrieb | `-r EP_REQ_IS_GRID_CONNECTED` |

**Die Liste enthält auch Antworten, Parameter, Container und Steuerbefehle.** Nicht jede Zeile lässt sich einzeln abfragen. Sende die Liste niemals automatisch an das Gerät. Die CLI sperrt einige bekannte Stellbefehle. Bei eigenen Einträgen und direkt eingegebenen Zahlen musst du vor der ersten Nutzung selbst prüfen, ob die Kennung eine reine Leseanfrage ist. Auch ein selbst gewählter Name wie `LADESTAND` ändert die Bedeutung der Kennung nicht.

## Gerät und Kanal auswählen

`-b` oder `-i` wählt das Gerät, zum Beispiel den ersten Wechselrichter. `--channel` bezeichnet einen Messpunkt an diesem Gerät. Beide zählen ab 0. Die meisten Einzelwerte brauchen keinen Kanal.

Frage zuerst die Anzahl ab. Liefert der Wechselrichter beispielsweise `2` für die Stringanzahl, sind die möglichen Kanäle `0` und `1`. Die gemeldete Höchstzahl belegt keine tatsächliche Belegung.

```sh
./e3dcset -r PVI_DC_MAX_STRING_COUNT -b 0 -q
```

| Messpunkt | Anzahl ermitteln mit `-r` | Beispiel für Kanal 0 |
|---|---|---|
| PV-String | `PVI_DC_MAX_STRING_COUNT` | `./e3dcset -r PVI_DC_POWER -b 0 --channel 0 -q` |
| AC-Phase | `PVI_AC_MAX_PHASE_COUNT` | `./e3dcset -r PVI_AC_VOLTAGE -b 0 --channel 0 -q` |
| Temperaturfühler | `PVI_TEMPERATURE_COUNT` | `./e3dcset -r PVI_TEMPERATURE -b 0 --channel 0 -q` |
| Zellblock | `BAT_REQ_DCB_COUNT` | `./e3dcset -r BAT_REQ_DCB_ALL_CELL_VOLTAGES -b 0 --channel 0 -j` |

Die Phasennummer steckt bei Zählerwerten wie `PM_POWER_L1` bereits im Namen. Dort entfällt `--channel`.

### Zelllisten verstehen

`BAT_REQ_DCB_ALL_CELL_VOLTAGES` liefert eine geordnete Liste von Einzelspannungen in Volt mit drei Nachkommastellen. Die Anzeigeauflösung sagt nichts über die Messgenauigkeit aus.

`BAT_REQ_DCB_ALL_CELL_TEMPERATURES` kann mehr Felder liefern, als Sensoren vorhanden sind. Die CLI behält alle Einträge und deren Reihenfolge bei. Lies für Modul 0 mit `./e3dcset -m 0 -j` das Feld `BAT_DCB_NR_SENSOR` im passenden Block unter `data.dcbs`. Meldet der Block zwei Sensoren, berücksichtige für die Temperaturauswertung nur die ersten beiden Einträge. Weitere Felder können Nullen oder andere gerätespezifische Daten enthalten.

## Eigene Namen verwenden

Du kannst den Ladestand auch mit `LADESTAND` abfragen. Dieser Name verweist auf dieselbe Anfrage wie `EMS_BAT_SOC` und gilt nur lokal in e3dcset. Lege im privaten Installationsordner mit einem Texteditor die Datei `meine.tags` an. Dafür reichen zwei Zeilen.

```ini
[EMS]
LADESTAND = 0x01000008 # Ladestand in Prozent
```

Prüfe die Datei und ihren Inhalt zuerst offline.

```sh
./e3dcset --check-tags -t meine.tags
./e3dcset -l 1 -t meine.tags
```

Für die anschließende Abfrage am Gerät verwendest du denselben Dateipfad.

```sh
./e3dcset -t meine.tags -r LADESTAND -q
```

`-t` wählt genau eine Datei. Wenn du beide Namen ohne `-t` verwenden möchtest, ergänze die Zeile `LADESTAND = 0x01000008` im vorhandenen Abschnitt `[EMS]` deiner privaten `e3dcset.tags`. Dann funktionieren sowohl `./e3dcset -r LADESTAND -q` als auch `./e3dcset -r EMS_BAT_SOC -q`.

Die Änderung gilt beim nächsten Programmstart. Ein Neubau ist für einfache Anfragen ohne zusätzliche Parameter über die vorhandenen Abfragewege nicht nötig.

### Regeln für die Datei

- Verwende einen der zehn Abschnitte aus der Tabelle. Im Namen sind Buchstaben von A bis Z, Ziffern, Punkt, Bindestrich und Unterstrich zulässig. Die erste Stelle darf keine Ziffer sein.
- Groß- und Kleinschreibung gelten bei Namen als gleich. Jeder Name muss eindeutig sein. Mehrere Namen dürfen dieselbe Kennung verwenden.
- Eine Kennung besteht aus `0x` und acht Hexziffern. Null ist ungültig. Eine Beschreibung nach `#` ist optional.
- Der Abschnitt `[INTERPRETATIONS]` ordnet Zahlenwerten einen Text zu. Beispielsweise bedeutet `0x02000001:1 = Ja` bei `PVI_ON_GRID` den Wert 1.
- `--check-tags` meldet Datei und Zeile bei Syntaxfehlern. Die Prüfung stellt weder die Wirkung einer Kennung noch die Unterstützung durch dein Gerät fest. Verwende nur geprüfte RSCP-Kennungen.

### Was bleibt im Programm festgelegt?

Die Datei steuert einfache Einzelabfragen. Für spezielle Kanaltypen, Container, Historienabfragen mit `-H` und Modulabfragen mit `-m` enthält das Programm eigene Abläufe. Ein neuer Dateieintrag erweitert die Modulabfrage nicht. Die Feldnamen von `-m 0 -j` bleiben auch bei umbenannten Tags gleich. Dieser Aufruf ignoriert die Tag-Datei einschließlich eines expliziten `-t`-Pfads.

## Wenn eine Abfrage fehlschlägt

| Meldung | Was tun? |
|---|---|
| Tag-Name nicht gefunden | Mit `-l` und demselben `-t`-Pfad die Kategorie prüfen. |
| Dieser Tag erfordert einen Kanal | Anzahl ermitteln und `--channel` mit einem passenden Index ab 0 ergänzen. |
| Alter EP-Eintrag | Die alten Doppelpunkt-Zeilen durch den aktuellen Abschnitt `[EP]` ersetzen. [Umstieg](MIGRATION.md#tag-datei-aktualisieren) |
| Code 6, nicht verfügbar | Die Anlage liefert den Wert derzeit nicht. Das kann das gesamte Ergebnis oder ein [einzelnes Feld der Systemspezifikationen](CLI.md#teilantwort-bei-systemspezifikationen) betreffen. |

Es wird keine Liste erfolgreich gelesener Tags gespeichert.

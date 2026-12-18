# Bestehende Installation aktualisieren

[Start](../README.md) · [Konfiguration](CONFIGURATION.md) · [Versionshistorie](CHANGELOG.md)

**Sichere vor dem Update die Konfiguration, das bisherige Programm und deine Tag-Datei.** Ältere Versionen führten `e3dcset.config` in Git. Beim Aktualisieren eines solchen Checkouts kann die Datei entfallen. Baue den neuen Stand in einem frischen Verzeichnis.

Die Beispiele setzen eine eigenständige Installation mit regulären Dateien in `$HOME/.local/share/e3dcset` voraus. Passe den Pfad für andere Installationen an. Bei einer Paketverwaltung oder symbolischen Links verwende den dafür vorgesehenen Updateweg. Pausiere automatische Aufrufe vor dem Austausch.

## 1. Bestand sichern

Führe die Schritte im selben Terminal aus. Die Sicherung enthält private Daten und gehört außerhalb eines Git-Verzeichnisses aufbewahrt.

```sh
ziel="$HOME/.local/share/e3dcset"
sicherung=$(mktemp -d "$HOME/e3dcset-backup.XXXXXXXX") &&
  cp -p "$ziel/e3dcset" "$ziel/e3dcset.config" "$ziel/e3dcset.tags" "$sicherung/" &&
  printf 'Sicherung in %s\n' "$sicherung"
```

Notiere den ausgegebenen Pfad. Wenn der Befehl fehlschlägt, kläre die Ursache vor dem nächsten Schritt.

## 2. Neue Version bauen

Starte in einem Ordner, in dem `e3dcset-neu` noch nicht existiert. Bleibe bis zum Abschluss im neuen Projektordner.

```sh
git clone --depth 1 https://github.com/mschlappa/e3dcset.git e3dcset-neu
cd e3dcset-neu
make
./e3dcset --check-tags
```

Optional prüft [`make test`](BUILDING.md) die CLI und das Protokoll mit einem Simulator.

## Tag-Datei aktualisieren

**Die korrigierten Kennungen stehen in der neuen Datei.** Ein reiner Programmtausch lässt falsche Adressen in der alten Liste bestehen. Die Dateiprüfung erkennt Syntaxfehler, aber keine formal gültige, falsch zugeordnete Adresse.

```sh
./e3dcset --check-tags -t "$ziel/e3dcset.tags"
diff -u "$ziel/e3dcset.tags" e3dcset.tags
```

`diff` liefert bei Unterschieden den Status 1. Acht Meldungen zu alten EP-Einträgen sind bei früheren Vorlagen möglich. Übernimm die neue Datei als Grundlage. Sie enthält den Abschnitt `[EP]`, den korrigierten Notstromstatus, die Systemspezifikationen und die korrigierten Wechselrichterkennungen.

- **Keine eigenen Einträge?** Verwende die neue Datei unverändert.
- **Eigene Tags oder Wertetexte?** Übertrage nur diese Ergänzungen in die passenden Abschnitte der neuen `e3dcset.tags`. Kopiere keine alten EP-Zeilen mit Doppelpunkten. [Format und Regeln](TAGS.md#regeln-für-die-datei)

Prüfe die fertige Datei erneut mit `./e3dcset --check-tags`. Die Prüfung muss vor dem Austausch erfolgreich sein.

## 3. Zuerst lesend vergleichen

Beide Programme verwenden dieselbe private Konfiguration und jeweils die zugehörige Tag-Datei.

```sh
"$ziel/e3dcset" -p "$ziel/e3dcset.config" -t "$ziel/e3dcset.tags" -r EMS_BAT_SOC -q
./e3dcset -p "$ziel/e3dcset.config" -t ./e3dcset.tags -r EMS_BAT_SOC -q
```

Wiederhole den Vergleich mit den Leseabfragen deiner Skripte. Prüfe Exit-Code, Format und Feldnamen. Zeitversetzte Leistungsmessungen können voneinander abweichen.

## Programm austauschen

Das Beispiel legt zuerst zwei neue Dateien im Zielverzeichnis an. Beide Umbenennungen erfolgen einzeln. Halte währenddessen automatische Aufrufe an. Die private Konfiguration bleibt am bisherigen Ort.

```sh
(
  set -eu
  test -n "$sicherung"
  cmp "$sicherung/e3dcset" "$ziel/e3dcset"
  cmp "$sicherung/e3dcset.tags" "$ziel/e3dcset.tags"
  test ! -L "$ziel/e3dcset"
  test ! -L "$ziel/e3dcset.tags"
  temp=$(mktemp -d "$ziel/.update.XXXXXXXX")
  cp -p "$ziel/e3dcset" "$ziel/e3dcset.tags" "$temp/"
  cat ./e3dcset > "$temp/e3dcset"
  cat ./e3dcset.tags > "$temp/e3dcset.tags"
  cmp ./e3dcset "$temp/e3dcset"
  cmp ./e3dcset.tags "$temp/e3dcset.tags"
  "$temp/e3dcset" --check-tags -t "$temp/e3dcset.tags"
  mv -f "$temp/e3dcset" "$ziel/e3dcset"
  mv -f "$temp/e3dcset.tags" "$ziel/e3dcset.tags"
  rmdir "$temp"
)
```

Prüfe nach dem Austausch die installierte Version. Starte erst nach erfolgreicher Prüfung Dienste und laufende `--watch`-Sitzungen neu.

```sh
"$ziel/e3dcset" -p "$ziel/e3dcset.config" -t "$ziel/e3dcset.tags" -r EMS_BAT_SOC -q
```

## Rückkehr zur vorherigen Version

Setze in einem neuen Terminal zuerst `ziel` und `sicherung` wieder auf die zuvor verwendeten vollständigen Pfade. Halte automatische Aufrufe an. Die folgenden Befehle stellen Programm und Tag-Datei gemeinsam aus der Sicherung wieder her. Eine inzwischen geänderte Konfiguration musst du separat vergleichen.

```sh
(
  set -eu
  test -n "$ziel"
  test -n "$sicherung"
  test -x "$sicherung/e3dcset"
  test -f "$sicherung/e3dcset.tags"
  temp=$(mktemp -d "$ziel/.restore.XXXXXXXX")
  cp -p "$sicherung/e3dcset" "$sicherung/e3dcset.tags" "$temp/"
  cmp "$sicherung/e3dcset" "$temp/e3dcset"
  cmp "$sicherung/e3dcset.tags" "$temp/e3dcset.tags"
  mv -f "$temp/e3dcset" "$ziel/e3dcset"
  mv -f "$temp/e3dcset.tags" "$ziel/e3dcset.tags"
  rmdir "$temp"
)
```

Wiederhole anschließend die Leseabfrage. Ein Programmwechsel macht bereits wirksame Geräteeinstellungen nicht rückgängig.

## Hinweise für bestehende Skripte

| Thema | Was ist zu prüfen? |
|---|---|
| Konfiguration | Die Vorlage heißt `e3dcset.config.example`. Nichtleere Anmeldevariablen haben einzeln Vorrang. Doppelte Schlüssel und unvollständige Grenzpaare führen zu Fehlern. |
| Tags | Namen müssen eindeutig sein. Für bestimmte PVI- und BAT-Abfragen ist [`--channel`](TAGS.md#gerät-und-kanal-auswählen) erforderlich. |
| Modul-JSON | `-m N -j` verwendet feste Feldnamen, unabhängig von Umbenennungen in der Tag-Datei. |
| Fehlerbehandlung | Exit-Code auswerten. Bei Systemspezifikationen können [einzelne Felder fehlen](CLI.md#teilantwort-bei-systemspezifikationen). |
| CSV | `--raw` und `--raw-unix` liefern Unix-Sekunden. Ältere lokale Versionen mit lesbaren Zeitangaben benötigen `--raw-local`. |
| Zeiträume | Die lokale Zeitzone des Rechners bestimmt die Kalendergrenzen. Zeitumstellungen und Schaltjahre können Zeilenzahlen und Summen beeinflussen. |
| Steuerung | `-d 0` fordert eine Grenze von 0 W an, `-d 1` eine Grenze von 1 W. Bei fehlender Bestätigung zuerst den Gerätezustand prüfen. |
| Eigene Builds | Quellen und Header liegen im Projektstamm. Kompiliere alle abhängigen C++-Dateien neu. |

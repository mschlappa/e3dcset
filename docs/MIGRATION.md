# Bestehende Installation aktualisieren

[Übersicht](../README.md) · [Konfiguration](CONFIGURATION.md) · [Versionshistorie](CHANGELOG.md)

## Vor dem Wechsel von v3.0.0

**Sichere zuerst die private Konfiguration und die Tag-Datei außerhalb des Git-Verzeichnisses.** Ältere Versionen führten `e3dcset.config` in Git. Beim Aktualisieren kann diese Datei entfallen oder Git lokale Änderungen melden. Verwende für den neuen Build ein separates Verzeichnis. Den bisherigen Checkout erst aufräumen, wenn der neue Stand geprüft ist.

| Bisherige Nutzung | Was beim Wechsel zu prüfen ist |
|---|---|
| Anmeldung über Datei oder Umgebung | Die drei [Variablen für die Anmeldung](CONFIGURATION.md) bleiben erhalten. Nichtleere Werte haben einzeln Vorrang. Adresse und Port bleiben in der Datei. |
| Bestehende Konfiguration | Doppelte Einträge, unvollständige Grenzpaare, ungültige Zahlen und Kalenderdaten führen zum Abbruch. Die Vorlage heißt `e3dcset.config.example`. |
| Installation direkt aus Git | Das Programm sucht weiterhin `e3dcset.config`. Die Datei ist jetzt lokal. Für andere Speicherorte `-p` und `-t` verwenden. |
| Skripte und Automatisierung | Exit-Code auswerten. Bei einer Teilantwort kann stdout bereits Daten enthalten, obwohl der Aufruf scheitert. |
| Historie als CSV | Wie in v3.0.0 liefert `--raw` Unix-Sekunden. `--raw-unix` ist gleichbedeutend. Für ältere lokale Varianten mit lesbarem Datum gibt es `--raw-local`. |
| Zeitreihen und Bilanzen | Die lokale Zeitzone des Rechners bestimmt die Kalendergrenzen. Zeitumstellungen und Schaltjahre können bisherige Zeilenzahlen und Summen ändern. |
| JSON und CSV | Pro Aufruf nur ein Ausgabeformat wählen. `-j` und `--raw` getrennt aufrufen. Bei `--info -j` ein einzelnes JSON-Dokument erwarten. |
| Steuerung | `-d 0` fordert eine Obergrenze von 0 W an. `-d 1` setzt eine Grenze von 1 W. Bei fehlender Bestätigung den Zustand vor einer Wiederholung prüfen. |
| Eigene Builds | Quellen und Header liegen jetzt im Projektstamm. Alte Objektdateien verwerfen. Bei Nutzung des RSCP-Codes alle davon abhängigen C++-Dateien neu kompilieren. |

## Zuerst lesend vergleichen

Die folgenden Beispiele setzen eine eigenständige Installation mit regulären Dateien in `$HOME/.local/share/e3dcset` voraus. Für einen Dienst den tatsächlichen Installationspfad einsetzen und als Eigentümer der Installation arbeiten. Bei Paketverwaltung oder symbolischen Links den zugehörigen Updateweg nutzen.

Im **neuen Checkout** bauen und beide Programme mit denselben privaten Einstellungen aufrufen. Setze ein abgeschlossenes Datum ein, für das Messwerte vorhanden sind.

```sh
make
make test
ziel="$HOME/.local/share/e3dcset"
datum=2026-12-16
"$ziel/e3dcset" -p "$ziel/e3dcset.config" -t "$ziel/e3dcset.tags" -H day -D "$datum" -j
./e3dcset -p "$ziel/e3dcset.config" -t "$ziel/e3dcset.tags" -H day -D "$datum" -j
```

Prüfe beide Rückgabewerte, die Struktur und die Bilanzwerte. Wiederhole die für deine Skripte wichtigen Leseabfragen. Neue Tags wie die Kategorie SYS erfordern gegebenenfalls einen separaten Abgleich der Tag-Datei. Eigene Ergänzungen erhalten.

## Programm austauschen

Ein Zeitfenster ohne geplante Stellbefehle wählen. Das Beispiel lässt Konfiguration und Tags unverändert. Es setzt ein leeres Sicherungsziel und ein Dateisystem mit harten Links voraus. Eine vorhandene `e3dcset.bak` bleibt erhalten und stoppt den Austausch. Beide Codeblöcke zum Austausch und zur Rückkehr sind für Linux und macOS gedacht.

```sh
(
    set -eu
    ziel="$HOME/.local/share/e3dcset"
    alt="$ziel/e3dcset"
    test -f "$alt" && test -x "$alt" && test ! -L "$alt" || exit 1
    test ! -e "$alt.bak" && test ! -L "$alt.bak" || exit 1
    temp=$(mktemp -d "$ziel/.update.XXXXXXXX")
    trap 'rm -f "$temp/e3dcset" && rmdir "$temp"' EXIT
    cp -p "$alt" "$temp/e3dcset"
    cat ./e3dcset > "$temp/e3dcset"
    cmp ./e3dcset "$temp/e3dcset"
    "$temp/e3dcset" --help >/dev/null
    ln "$alt" "$alt.bak"
    mv -f "$temp/e3dcset" "$alt"
)
```

Die Umbenennung im Zielverzeichnis ersetzt das Programm in einem Schritt. Laufende Prozesse behalten ihre bisherige Version. Bei einem neuen Aufruf wird die neue Datei verwendet. Wiederhole danach den Lesetest über den regulären Installationspfad. Stelle bei einer dauerhaften `--watch`-Sitzung sicher, dass sie neu gestartet wird.

## Rückkehr zur vorherigen Version

Das folgende Beispiel stellt das frühere Programm aus `e3dcset.bak` wieder her und lässt die Sicherung bestehen. Anschließend die Leseabfrage erneut prüfen.

```sh
(
    set -eu
    ziel="$HOME/.local/share/e3dcset"
    alt="$ziel/e3dcset"
    test -f "$alt.bak" && test -x "$alt.bak" && test ! -L "$alt.bak" || exit 1
    test -f "$alt" && test ! -L "$alt" || exit 1
    temp=$(mktemp -d "$ziel/.restore.XXXXXXXX")
    trap 'rm -f "$temp/e3dcset" && rmdir "$temp"' EXIT
    cp -p "$alt.bak" "$temp/e3dcset"
    cmp "$alt.bak" "$temp/e3dcset"
    mv -f "$temp/e3dcset" "$alt"
)
```

Ein Programmwechsel macht bereits wirksame Geräteeinstellungen nicht rückgängig. Prüfe bei einer gestörten Nachtladung insbesondere Entladegrenze, Automatik und Reserve. Die frühere Quellversion bleibt unter [v3.0.0](https://github.com/mschlappa/e3dcset/tree/v3.0.0) verfügbar.

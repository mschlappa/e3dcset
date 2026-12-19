# Konfiguration und Zugangsdaten

[Übersicht](../README.md) · [Befehle](CLI.md) · [Migration](MIGRATION.md)

Die [Vorlage](../e3dcset.config.example) enthält eine Beispieladresse und leere Anmeldefelder. Kopiere sie vor der Bearbeitung in eine private Datei außerhalb des Repositorys. `e3dcset.config`, lokale Konfigurationen mit der Endung `.local.config` und `.env` sind in Git ausgeschlossen. Die CLI lädt keine `.env`-Datei selbst.

## Erste Einrichtung

Im [Schnellstart](../README.md#schnellstart) wird die Vorlage nach `$HOME/.local/share/e3dcset/e3dcset.config` kopiert. Ersetze die Beispieladresse und fülle die drei Anmeldefelder aus. Achte besonders auf den Unterschied zwischen dem Passwort des Benutzers und dem RSCP-Passwort des Geräts. Du kannst dieselbe Datei später für eine neue Programmversion weiterverwenden.

## Datei auswählen

Standardmäßig sucht das Programm `e3dcset.config` und `e3dcset.tags` im aktuellen Arbeitsverzeichnis. Bei einem Dienst oder einem anderen Arbeitsverzeichnis beide Pfade explizit setzen.

```sh
ziel="$HOME/.local/share/e3dcset"
"$ziel/e3dcset" -p "$ziel/e3dcset.config" -t "$ziel/e3dcset.tags" -r EMS_BAT_SOC -q
```

Eine Zeile hat die Form `schlüssel = wert`. Leerzeichen um das Gleichheitszeichen sind optional. Leerzeilen und ganze Kommentarzeilen mit `#` werden übersprungen. Jeder Schlüssel darf nur einmal vorkommen. Kommentare auf eine eigene Zeile schreiben.

## Welche Werte gelten?

| Feld in der Datei | Umgebungsvariable | Bedeutung |
|---|---|---|
| `server_ip` | – | IPv4-Adresse des S10 |
| `server_port` | – | TCP-Port von 1 bis 65535, üblicherweise 5033 |
| `e3dc_user` | `E3DC_USER` | Benutzername |
| `e3dc_password` | `E3DC_PASSWORD` | Passwort für die Anmeldung |
| `aes_password` | `E3DC_AES_PASSWORD` | RSCP-Passwort der Anlage |
| `debug` | – | 0 für normalen Betrieb, 1 für Diagnosen auf stderr |

Die CLI entscheidet **für jedes Anmeldefeld einzeln**. Eine gesetzte, nichtleere Variable hat Vorrang. Eine leere oder fehlende Variable lässt den Dateiwert gelten. So kann beispielsweise der Benutzername in der Datei stehen, während der Dienst beide Passwörter beim Start bereitstellt. Für Adresse und Port bleibt die Datei erforderlich. Alle drei Anmeldefelder müssen nach der Auswahl gefüllt sein.

Jedes Anmeldefeld fasst maximal 127 Bytes. Für die RSCP-Verschlüsselung zählen die ersten 32 Bytes des RSCP-Passworts. Dateirechte auf den Dienstbenutzer beschränken, zum Beispiel mit `chmod 600 e3dcset.config`. Vor Weitergabe von Diagnosen auch Seriennummern und Anlagenkennungen entfernen.

## Grenzen für Stellbefehle

| Schlüssel | Einheit | Wann erforderlich? |
|---|---|---|
| `MIN_LEISTUNG` und `MAX_LEISTUNG` | W | Für `-c` und `-d` |
| `MIN_LADUNGSMENGE` und `MAX_LADUNGSMENGE` | Wh | Für `-e` |
| `MAX_RESERVE` | Wh | Optional für `-E` |

Ein eingetragenes Paar muss vollständig sein. Der Mindestwert darf dem Höchstwert entsprechen. Beide Werte sind ganze Zahlen ab 0. Für die Entladesperre mit `-d 0` muss `MIN_LEISTUNG = 0` gelten. Für den Stopp einer manuellen Ladung mit `-e 0` muss `MIN_LADUNGSMENGE = 0` gelten. Die Reserve `-E` ist eine separate Geräteeinstellung.

### Tippfehler bei der Notstromreserve abfangen

Mit `MAX_RESERVE` kannst du die Reserve auf eine zu deiner Anlage passende Obergrenze in ganzen Wh begrenzen. Wähle den Wert so, dass auch deine geplante Nachtladung und die Rückstellung möglich sind.

```ini
# Beispiel für eine zulässige Reserve bis einschließlich 11.000 Wh
MAX_RESERVE = 11000
```

Damit bleibt `-E 10000` möglich. Bei `-d 0 -E 80000` bricht das Programm vor dem Verbindungsaufbau ab. Auch die Entladegrenze bleibt dann unverändert. `MAX_RESERVE = 0` lässt nur `-E 0` zu.

Ohne diesen Eintrag verhält sich `-E` wie bisher. Die Prüfung erfolgt nur bei Aufrufen mit `-E`. Ein ungültiger Eintrag verhindert diese Aufrufe, während du weiterhin Messwerte abfragen kannst. Die Grenze gilt für e3dcset selbst und ändert keine Geräteeinstellung.

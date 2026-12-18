# e3dcset für E3/DC S10

[![Build und Offline-Tests](https://github.com/mschlappa/e3dcset/actions/workflows/build.yml/badge.svg)](https://github.com/mschlappa/e3dcset/actions/workflows/build.yml)

Wie voll ist der Speicher? Wie viel Strom liefert die PV-Anlage gerade? Mit `e3dcset` liest du diese Werte im Terminal direkt von deinem S10 über das lokale Netzwerk. Das Programm läuft unter Linux und macOS und liefert auf Wunsch JSON oder CSV.

**[Erste Installation](#schnellstart) · [Bestehende Installation aktualisieren](docs/MIGRATION.md) · [Messwerte finden](docs/TAGS.md) · [Alle Befehle](docs/CLI.md)**

## Schnellstart

Ziel ist eine Zahl wie `37` für **37 % Batterieladung**. Alle Beispiele auf dieser Seite lesen nur Daten. Die ersten beiden Schritte funktionieren auch ohne S10.

### 1. Herunterladen und bauen

Öffne ein Terminal. Du brauchst Git, Make und einen C++11-Compiler. Falls etwas fehlt, folge der [Anleitung für Linux und macOS](docs/BUILDING.md).

```sh
git clone --depth 1 https://github.com/mschlappa/e3dcset.git
cd e3dcset
make
./e3dcset --check-tags
```

Erscheint `OK` mit der Anzahl der Tags, ist das Programm gebaut und die Liste der Messwerte lesbar. Ein **Tag** ist ein Name für einen Wert oder eine Funktion des S10.

### 2. Privaten Ordner anlegen

Bleib im heruntergeladenen Projektordner. Die folgenden Zeilen kopieren das Programm, die Tag-Liste und eine leere Anmeldevorlage in deinen Benutzerordner. Existiert das Ziel schon, bricht der Kopiervorgang vor dem Überschreiben ab. Nutze dann die [Update-Anleitung](docs/MIGRATION.md).

```sh
(
  set -eu
  umask 077
  ziel="$HOME/.local/share/e3dcset"
  mkdir -p "$HOME/.local/share"
  mkdir "$ziel"
  cp e3dcset e3dcset.tags "$ziel/"
  cp e3dcset.config.example "$ziel/e3dcset.config"
)
```

### 3. Verbindung einrichten

Dein S10 muss im lokalen Netzwerk erreichbar sein und RSCP-Zugriffe zulassen. Öffne die private Datei mit einem Texteditor, zum Beispiel mit `nano`.

```sh
cd "$HOME/.local/share/e3dcset"
nano e3dcset.config
```

| Feld | Was trage ich ein? |
|---|---|
| `server_ip` | Lokale IPv4-Adresse des S10. Ersetze die Beispieladresse. |
| `server_port` | RSCP-Port der Anlage, üblicherweise `5033` |
| `e3dc_user` | Benutzername für die Anmeldung am S10 |
| `e3dc_password` | Passwort dieses Benutzers |
| `aes_password` | Separates RSCP-Passwort der Anlage |

Die Leistungsgrenzen kannst du für die erste Abfrage unverändert lassen. In `nano` speicherst du mit **Strg+O**, **Enter** und beendest mit **Strg+X**. Behalte die Datei für dich. Alternativ kannst du die [Anmeldedaten über Umgebungsvariablen setzen](docs/CONFIGURATION.md).

### 4. Ladestand abfragen

```sh
./e3dcset -r EMS_BAT_SOC -q
```

`-r` fragt den angegebenen Tag ab. `-q` gibt nur den Wert aus. Erscheint eine Zahl zwischen 0 und 100, funktioniert die Verbindung.

**Keine Zahl erhalten?** Prüfe zuerst mit `pwd`, ob du im Ordner `$HOME/.local/share/e3dcset` bist. Bei einem Verbindungsfehler prüfe Adresse und Port, bei einem Anmeldefehler beide Passwörter. [Weitere Fehler beheben](docs/CLI.md#rückgabe-und-fehlersuche)

## Weitere Abfragen

Starte die Befehle aus dem privaten Ordner. In einem neuen Terminal wechselst du mit `cd "$HOME/.local/share/e3dcset"` dorthin.

| Ich möchte … | Befehl |
|---|---|
| die aktuelle PV-Leistung in Watt sehen | `./e3dcset -r EMS_POWER_PV -q` |
| den Hausverbrauch als JSON lesen | `./e3dcset -r EMS_POWER_HOME -j` |
| das erste Batteriemodul mit Zellblöcken ansehen | `./e3dcset -m 0` |
| die heutige Energiebilanz abrufen | `./e3dcset -H day` |
| den Wochenverlauf als CSV ausgeben | `./e3dcset -H week --raw` |
| die Tag-Kategorien offline auflisten | `./e3dcset -l` |

## Weiterführende Anleitungen

- [Tags und Kanäle](docs/TAGS.md) erklärt eigene Messwerte, Zellblöcke, PV-Strings und Phasen.
- [Skripte, JSON und CSV](docs/SCRIPTS.md) zeigt, wie du Ergebnisse und Fehler verarbeitest.
- [Befehlsreferenz](docs/CLI.md) beschreibt alle Optionen. **[Stellbefehle](docs/CLI.md#einstellungen-ändern) verändern Geräteeinstellungen.** Prüfe vor dem ersten Einsatz die Grenzen deiner Anlage.
- [Build und Tests](docs/BUILDING.md) · [Architektur](docs/ARCHITECTURE.md) · [Versionshistorie](docs/CHANGELOG.md)

# e3dcset – den Speicher deines E3/DC S10 steuern

[![Build und Offline-Tests](https://github.com/mschlappa/e3dcset/actions/workflows/build.yml/badge.svg)](https://github.com/mschlappa/e3dcset/actions/workflows/build.yml)

Mit `e3dcset` steuerst du den Batteriespeicher deines E3/DC S10. Du kannst die Lade- und Entladeleistung begrenzen, eine Speicherladung anfordern und die Notstromreserve einstellen. Über die Messwerte siehst du, was der Speicher tatsächlich macht.

Die Idee entstand im Winter. Wenn die PV-Anlage zu wenig Strom liefert, möchtest du vielleicht günstige Stunden nutzen, um den Speicher für den Morgen zu laden.

| Was möchtest du erreichen? | Welcher Befehl passt? |
|---|---|
| „Morgens sollen möglichst 80 % im Speicher sein.“ | [Mit `-E` die Notstromreserve vorübergehend anheben](#einen-ladestand-anstreben) |
| „Ich möchte jetzt 1 kWh nachladen.“ | [Mit `-e` eine feste Energiemenge anfordern](#eine-feste-energiemenge-nachladen) |
| „Das Auto soll beim Laden den Hausspeicher nicht leeren.“ | [Mit `-d` die Entladeleistung begrenzen](#leistungsgrenzen-einstellen) |

Das Kommandozeilenprogramm läuft unter Linux und macOS und kommuniziert direkt mit dem S10 im lokalen Netzwerk. Für eigene Skripte gibt es Einzelwerte, JSON und CSV.

**[Installieren und verbinden](#schnellstart) · [Speicher steuern](#speicher-steuern) · [Messwerte und Historie](#messwerte-und-historie) · [Aktualisieren](docs/MIGRATION.md)**

## Was sind RSCP und Tags?

**RSCP** ist das Protokoll, über das sich e3dcset und dein S10 im lokalen Netzwerk verständigen. E3/DC legt fest, welche numerische Kennung (ein **Tag**) für welche Abfrage, Antwort oder Gerätefunktion steht.

Um den Ladestand abzufragen, gibst du in e3dcset einfach `EMS_BAT_SOC` an. Das Programm schlägt die passende Kennung in [`e3dcset.tags`](e3dcset.tags) nach und sendet sie an das S10. Du kannst auch [eigene Namen wie `LADESTAND` vergeben](docs/TAGS.md#eigene-namen-verwenden).

## Schnellstart

### 1. Installieren

Öffne ein Terminal. Du brauchst Git, Make und einen C++11-Compiler. Falls etwas fehlt, folge der [Anleitung für Linux und macOS](docs/BUILDING.md).

```sh
git clone https://github.com/mschlappa/e3dcset.git
cd e3dcset
make setup
```

`make setup` baut das Programm, prüft die Tag-Liste und legt beides zusammen mit einer Konfigurationsvorlage in `~/.local/share/e3dcset` ab. Dafür brauchst du weder `sudo` noch eine Verbindung zum S10. Existiert der Ordner schon, bricht die Einrichtung ab. Zum [Aktualisieren](docs/MIGRATION.md) gibt es eine eigene Anleitung.

### 2. Verbindung einrichten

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

Für den Verbindungstest kannst du die Leistungsgrenzen unverändert lassen. In `nano` speicherst du mit **Strg+O**, **Enter** und beendest mit **Strg+X**. Behalte die Datei für dich. Alternativ kannst du die [Anmeldedaten über Umgebungsvariablen setzen](docs/CONFIGURATION.md).

### 3. Ladestand abfragen

Beim ersten Test liest du nur den Ladestand aus. Die Einstellungen am S10 bleiben unverändert.

```sh
./e3dcset -r EMS_BAT_SOC -q
```

Mit `-r EMS_BAT_SOC` fragst du den Ladestand in Prozent ab. `-q` gibt nur den Wert aus. Erscheint eine Zahl zwischen 0 und 100, funktioniert die Verbindung.

**Keine Zahl erhalten?** Prüfe zuerst mit `pwd`, ob du im Ordner `$HOME/.local/share/e3dcset` bist. Bei einem Verbindungsfehler prüfe Adresse und Port, bei einem Anmeldefehler beide Passwörter. [Weitere Fehler beheben](docs/CLI.md#rückgabe-und-fehlersuche)

## Speicher steuern

**Die Stellbefehle ändern Einstellungen am S10 und können Netzstrombezug auslösen.** Prüfe zuerst die [Grenzwerte deiner Konfiguration](docs/CONFIGURATION.md) und notiere die bisherigen Einstellungen. Die Beispiele sind einzelne Aktionen. Wähle nur die aus, die du ausführen möchtest.

### Einen Ladestand anstreben

Bei einem Speicher mit 10 kWh fehlen von 30 auf 80 % rechnerisch 5 kWh, von 60 auf 80 % nur 2 kWh. Mit **`-E` (großes E)** gibst du in beiden Fällen dieselbe Notstromreserve vor. Liegt der Ladestand darunter, kann das S10 aus dem Netz nachladen. So musst du die fehlende Energiemenge abends nicht neu ausrechnen.

> **Wichtig**
>
> Setze die Notstromreserve nach dem Laden mit `-E` wieder auf deinen regulären Wert zurück.
>
> Sobald der gewünschte Ladestand erreicht ist oder das Ladezeitfenster endet, führst du den zweiten `-E`-Befehl selbst oder per Zeitsteuerung aus. Sonst bleibt die erhöhte Reserve aktiv und du kannst weniger Speicherenergie für den Hausverbrauch nutzen. `-a` allein setzt die Reserve nicht zurück.

#### Beispiel für eine Nachtladung von 00:00 bis 05:00 Uhr

Bei 10.000 Wh nutzbarer Kapazität entsprechen 80 % Ladestand rechnerisch 8.000 Wh. Die reguläre Notstromreserve beträgt in diesem Beispiel 4.000 Wh. Passe beide Werte an deine Anlage an.

| Zeitpunkt | Aktion | Befehl |
|---|---|---|
| Vorher | Reguläre Notstromreserve abfragen und notieren | `./e3dcset -r EP_REQ_EP_RESERVE -j` |
| 00:00 Uhr | Reserve vorübergehend auf 8.000 Wh anheben | `./e3dcset -E 8000` |
| Während der Ladung | Ladestand in Prozent prüfen | `./e3dcset -r EMS_BAT_SOC -q` |
| Bei 80 % oder spätestens um 05:00 Uhr | **Notierte Reserve wiederherstellen**, hier 4.000 Wh | `./e3dcset -E 4000` |

Nach der Rückstellung kann das S10 die Energie oberhalb der regulären Reserve wieder für den Hausverbrauch nutzen. Die Rückstellung selbst erzwingt keine Entladung.

`-E` setzt eine Reserve in **Wh**. Sie ist keine Ladeobergrenze und garantiert weder einen sofortigen Ladestart noch exakt 80 %. Das S10 entscheidet, wann es nachlädt.

### Eine feste Energiemenge nachladen

Mit **`-e` (kleines e)** forderst du eine zusätzliche Energiemenge an. Der erreichte Ladestand hängt davon ab, wie voll der Speicher vorher war.

Die Energiemenge gibst du in **Wattstunden (Wh)** an. 1.000 Wh entsprechen 1 kWh.

| Ich möchte … | Befehl |
|---|---|
| eine manuelle Ladung von 1 kWh anfordern | `./e3dcset -e 1000` |
| die manuelle Ladung stoppen | `./e3dcset -e 0` |
| die manuelle Ladung stoppen und zur Leistungsautomatik zurückkehren | `./e3dcset -a -e 0` |

Du kannst Menge und Leistung kombinieren. Mit `./e3dcset -c 2400 -d 0 -e 1000` forderst du 1 kWh an, begrenzt die Ladeleistung auf 2.400 W und setzt die Entladegrenze auf 0 W. Plane auch die Rückkehr zur gewünschten Leistungsregelung ein.

### Leistungsgrenzen einstellen

Die Leistung in **Watt (W)** gibt an, wie schnell der Speicher laden oder entladen darf.

| Ich möchte … | Befehl |
|---|---|
| die aktuellen Leistungsgrenzen ansehen | `./e3dcset -r EMS_GET_POWER_SETTINGS -j` |
| die Ladeleistung auf höchstens 2.400 W begrenzen | `./e3dcset -c 2400` |
| das Entladen vorübergehend unterbinden, etwa während das Auto lädt | `./e3dcset -d 0` |
| die Leistungsregelung wieder dem S10 überlassen | `./e3dcset -a` |

Eine Leistungsgrenze allein startet keine Ladung. Mit `-a` aktivierst du die Automatik. Wer zuvor eigene Grenzen verwendet hat, muss diese bei Bedarf wieder setzen.

Wenn du zugleich das Auto lädst, kannst du mit `./e3dcset -d 0 -E 8000` die Entladung sperren und die Reserve anheben. War vorher die Automatik aktiv und die Reserve auf 4.000 Wh eingestellt, stellt `./e3dcset -a -E 4000` diesen Zustand wieder her. [Zulässige Kombinationen und Grenzwerte](docs/CLI.md#einstellungen-ändern)

### Lädt der Speicher tatsächlich?

Mit dieser Leseabfrage siehst du die aktuelle Batterieleistung in Watt.

```sh
./e3dcset -r EMS_POWER_BAT -q
```

Ein positiver Wert bedeutet Laden, ein negativer Entladen. Bei 0 W meldet der S10 gerade keinen Leistungsfluss. Über den Ladestand (`-r EMS_BAT_SOC -q`) kannst du die Entwicklung über längere Zeit verfolgen.

Bei einer fehlenden Bestätigung kann ein Teil des Auftrags bereits wirksam sein. Prüfe den Zustand vor einer Wiederholung. [Stellbefehle in Skripten verwenden](docs/SCRIPTS.md#stellbefehle-automatisieren)

## Messwerte und Historie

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
- [Befehlsreferenz](docs/CLI.md) beschreibt alle Optionen und enthält Hinweise zur Fehlersuche.
- [Build und Tests](docs/BUILDING.md) · [Architektur](docs/ARCHITECTURE.md) · [Versionshistorie](docs/CHANGELOG.md)

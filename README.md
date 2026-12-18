# e3dcset für E3/DC S10

[![Build und Offline-Tests](https://github.com/mschlappa/e3dcset/actions/workflows/build.yml/badge.svg)](https://github.com/mschlappa/e3dcset/actions/workflows/build.yml)

Mit `e3dcset` liest du Ladestand, PV-Leistung, Zellblöcke und Energiebilanzen direkt am S10 über RSCP. Für Skripte gibt es Einzelwerte, JSON und CSV. Das Programm kann auch Leistungsgrenzen und die Notstromreserve ändern. Es läuft eigenständig unter Linux und macOS.

**Du verwendest bereits eine ältere Version?** Lies vor dem Wechsel die [Migrationsanleitung](docs/MIGRATION.md). Sichere deine Einstellungen außerhalb des Checkouts. Die neue Vorlage heißt `e3dcset.config.example`.

## Erste Abfrage

Voraussetzungen sind ein C++11-Compiler, Make und ein S10 mit erreichbarer RSCP-Schnittstelle. Alle Beispiele im Schnellstart sind Lesezugriffe.

```sh
git clone https://github.com/mschlappa/e3dcset.git
cd e3dcset
make
./e3dcset --help
./e3dcset -l 1
```

Lege das Programm und seine Einstellungen in einem eigenen Ordner ab. Die letzte Kopie mit `cp -n` schützt eine vorhandene Konfiguration. Für Updates nutze den [Ablauf mit Sicherung](docs/MIGRATION.md#programm-austauschen).

```sh
umask 077
ziel="$HOME/.local/share/e3dcset"
mkdir -p "$ziel"
cp e3dcset e3dcset.tags "$ziel/"
cp -n e3dcset.config.example "$ziel/e3dcset.config"
cd "$ziel"
chmod 600 e3dcset.config
nano e3dcset.config
```

Trage die IPv4-Adresse und den RSCP-Port deines S10 ein. Ergänze Benutzername, Passwort und RSCP-Passwort in der privaten Datei oder nutze die [drei Umgebungsvariablen](docs/CONFIGURATION.md). Nichtleere Variablen haben für das jeweilige Feld Vorrang. Halte die Anmeldedaten aus dem Repository, aus Screenshots und aus Fehlerberichten heraus.

```sh
./e3dcset -r EMS_BAT_SOC -q
./e3dcset -r EMS_POWER_PV -j
./e3dcset -m 0 -j
./e3dcset -H day -j
./e3dcset -H week --raw
```

Die erste Zeile liefert den Ladestand in Prozent. Die folgenden Abfragen zeigen PV-Leistung, Batterieinformationen mit Zellblöcken, die Tagesbilanz und den Wochenverlauf. `--raw` liefert Unix-Sekunden. Für lokale Uhrzeiten verwende `--raw-local`.

## Was möchtest du tun?

| Aufgabe | Anleitung |
|---|---|
| Messwerte lesen, CSV verarbeiten oder Leistung begrenzen | [Befehlsreferenz](docs/CLI.md) |
| Einstellungen und Zugangsdaten einrichten | [Konfiguration](docs/CONFIGURATION.md) |
| Eine bestehende Installation aktualisieren oder zurücksetzen | [Migration und Rückkehr zur vorherigen Version](docs/MIGRATION.md) |
| EnergyLink anbinden und die Nachtladung verstehen | [EnergyLink](docs/ENERGYLINK.md) |
| Ablauf, RSCP und die schnellere Modulabfrage nachvollziehen | [Architektur](docs/ARCHITECTURE.md) |
| Kompilieren und ohne Gerät testen | [Build und Tests](docs/BUILDING.md) |
| Änderungen seit der letzten Version nachlesen | [Versionshistorie](docs/CHANGELOG.md) |

**Vor dem ersten Stellbefehl** die Leistungs- und Energiegrenzen der eigenen Anlage prüfen. Bei fehlender Bestätigung zuerst am Gerät nachsehen, welche Einstellung bereits wirksam ist. Das Programm wiederholt Stellbefehle nicht automatisch.

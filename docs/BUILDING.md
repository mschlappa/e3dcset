# Build und Tests

[Übersicht](../README.md) · [Architektur](ARCHITECTURE.md) · [Migration](MIGRATION.md)

Im Projektstamm baut `make` das Programm `./e3dcset`. Der Build benötigt einen C++11-Compiler und Make. Unter macOS gehören beide zu den Command Line Tools. Unter Debian und Ubuntu enthält `build-essential` die Werkzeuge. Wer vorhandene Builds aus v3 hat, sollte in einem eigenen, frischen Checkout bauen.

```sh
make
./e3dcset --help
./e3dcset -l
```

Für die Offline-Tests werden zusätzlich Python 3.8 oder neuer, zlib mit Entwicklungsdateien und Zeitzonendaten für `Europe/Berlin` benötigt. Unter Debian und Ubuntu heißen die Pakete `python3`, `zlib1g-dev` und `tzdata`.

| Ziel | Funktion |
|---|---|
| `make test` | CLI mit simuliertem Gerät, RSCP-Protokoll und lokales Socket-Paar prüfen |
| `make sanitize` | Die Tests mit AddressSanitizer und UndefinedBehaviorSanitizer wiederholen |
| `make test-energylink` | Optional die [Integration mit EnergyLink](ENERGYLINK.md#integration-ohne-anlage-testen) prüfen |
| `make clean` | Das gebaute Programm und das Verzeichnis `.build` im Checkout entfernen |

Für einen Compilerwechsel zuerst den alten Build entfernen. Diese Befehle ausschließlich im Quellverzeichnis verwenden.

```sh
make clean
make CXX=clang++ all test
make CXX=clang++ sanitize
```

Alle Tests arbeiten ohne Anlage. Die [Testkonfiguration](../tests/fixture.config) enthält ausschließlich synthetische Werte. Der Simulator ersetzt beim Linken die TCP-Anbindung. Die ausführbare Datei für den Betrieb entsteht mit `make`.

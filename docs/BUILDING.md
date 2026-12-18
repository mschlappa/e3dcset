# Build und Tests

[Übersicht](../README.md) · [Architektur](ARCHITECTURE.md) · [Migration](MIGRATION.md)

## Werkzeuge einrichten

Für den [Schnellstart](../README.md#schnellstart) brauchst du Git, Make und einen C++11-Compiler. Mit diesen Befehlen prüfst du, ob sie verfügbar sind.

```sh
git --version
make --version
c++ --version
```

**Debian, Ubuntu und Raspberry Pi OS** bieten Git und die Build-Werkzeuge als Pakete an.

```sh
sudo apt update
sudo apt install git build-essential
```

**macOS** enthält Git, Make und Clang in den Command Line Tools. Falls sie fehlen, starte die Installation über das Terminal.

```sh
xcode-select --install
```

## Kompilieren

Im Projektstamm baut `make` das Programm `./e3dcset`. Wer vorhandene Builds aus v3 hat, sollte in einem eigenen, frischen Checkout bauen.

```sh
make
./e3dcset --help
./e3dcset --check-tags
./e3dcset -l
```

## Tests ohne Anlage

Für die Offline-Tests werden zusätzlich Python 3.8 oder neuer, zlib mit Entwicklungsdateien und Zeitzonendaten für `Europe/Berlin` benötigt. Unter Debian und Ubuntu heißen die Pakete `python3`, `zlib1g-dev` und `tzdata`.

| Ziel | Funktion |
|---|---|
| `make test` | CLI mit simuliertem Gerät, RSCP-Protokoll und lokales Socket-Paar prüfen |
| `make sanitize` | Die Tests mit AddressSanitizer und UndefinedBehaviorSanitizer wiederholen |
| `make clean` | Das gebaute Programm und das Verzeichnis `.build` im Checkout entfernen |

Für einen Compilerwechsel zuerst den alten Build entfernen. Diese Befehle ausschließlich im Quellverzeichnis verwenden.

```sh
make clean
make CXX=clang++ all test
make CXX=clang++ sanitize
```

Alle Tests arbeiten ohne Anlage. Die [Testkonfiguration](../tests/fixture.config) enthält ausschließlich synthetische Werte. Der Simulator ersetzt beim Linken die TCP-Anbindung. Die ausführbare Datei für den Betrieb entsteht mit `make`.

## Was wurde am S10 geprüft?

An einem S10 wurden unter anderem der Ladestand, Modul- und Zellblockdaten, die Zählerwerte, die drei Wechselrichterphasen und die Notstromstatuswerte gelesen. Der Wechselrichter beantwortete die Abfragen für beide PV-Strings. Beide lieferten beim abendlichen Test 0 W. Die Prüfung der Stringleistung bei aktiver PV-Erzeugung steht noch aus.

Die spätere Ausgabe von Zellspannungen mit drei Nachkommastellen ist im Simulator geprüft. Der Test am Gerät verwendete noch zwei Nachkommastellen. Für andere Geräte und Firmwarestände kann die Verfügbarkeit einzelner Tags abweichen.

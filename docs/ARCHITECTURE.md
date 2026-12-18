# Wie eine RSCP-Abfrage abläuft

[Übersicht](../README.md) · [Befehle](CLI.md) · [Skripte](SCRIPTS.md)

`e3dcset` ist ein Kommandozeilenprogramm. Für eine Geräteabfrage öffnet es eine TCP-Verbindung, meldet sich an und arbeitet den Auftrag ab. Bei `--watch` und beim Auslesen mehrerer Zellblöcke nutzt es die bestehende Verbindung weiter.

## Zuständigkeiten

| Datei | Aufgabe |
|---|---|
| [Input.cpp](../Input.cpp) und [Input.h](../Input.h) | Optionen in `CommandContext` sammeln, Werte und Konfiguration prüfen, Zeiträume berechnen |
| [e3dcset.cpp](../e3dcset.cpp) | Verbindung aufbauen, Anfragen erzeugen, Antworten zuordnen und ausgeben |
| [TagFile.cpp](../TagFile.cpp) | Namen, Kennungen, Beschreibungen und Wertetexte einlesen und lokal prüfen |
| [ReadQuery.cpp](../ReadQuery.cpp) | Gerätecontainer, Indizes und Kanäle für Einzelabfragen aufbauen und die Antwort zuordnen |
| [RscpProtocol.cpp](../RscpProtocol.cpp) | RSCP-Werte, Container und Frames serialisieren und lesen, Längen und Prüfsummen prüfen |
| [RscpTags.h](../RscpTags.h) und [RscpTypes.h](../RscpTypes.h) | Kennungen und Typen definieren |
| [e3dcset.tags](../e3dcset.tags) | Namen, Beschreibungen und Interpretationen für die CLI bereitstellen |
| [SocketConnection.cpp](../SocketConnection.cpp) | TCP-Verbindung herstellen, Daten senden und empfangen |
| [AES.cpp](../AES.cpp) | Die vom Gerät verwendete Rijndael-Variante mit 256-Bit-Schlüssel und 256-Bit-Blöcken im CBC-Modus verarbeiten |
| [JsonOutput.cpp](../JsonOutput.cpp) | Zeichenketten maskieren, Messwerte formatieren und die Modulantwort zusammensetzen |

## Vom Aufruf zur Antwort

1. `main` liest die Argumente und lädt die Tag-Datei bei Bedarf. `-l` und `--check-tags` enden nach der lokalen Ausgabe. Für Gerätebefehle folgen die Auflösung des Tags und die Prüfung von Konfiguration und Betriebsart.
2. `connectToServer` öffnet die Verbindung und initialisiert die Verschlüsselung. `mainLoop` sendet zuerst die Anmeldung. Erst wenn das Gerät sie bestätigt, beginnt der eigentliche Auftrag.
3. `createRequest` erstellt den nächsten Frame und vermerkt, welche Antwort-Tags erwartet werden. Der Client verschlüsselt den auf volle Blöcke aufgefüllten Frame und sendet ihn.
4. `receiveLoop` sammelt die empfangenen Bytes. TCP kann einen Frame teilen oder mehrere Frames zusammen liefern. `processReceiveBuffer` prüft jeden vollständigen Frame und ordnet passende Antworten dem Auftrag zu.
5. `validResponse` prüft Typen, Feldlängen und verschachtelte Fehler. Für [Teilantworten bei Systemspezifikationen](CLI.md#teilantwort-bei-systemspezifikationen) gilt eine enge Ausnahme. Bei Einzelabfragen prüft `query::unpack` die erwarteten Geräte- und Kanalindizes. Nach erfolgreicher Verarbeitung durch `handleResponseValue` entfällt die ausstehende Bestätigung.
6. Bei einer Modulabfrage folgt gegebenenfalls der nächste Zellblock. Bei `--watch` wartet der Client die gewählte Zeit. Sonst schließt er die Verbindung.

Die Verbindung wartet beim Aufbau bis zu 3 Sekunden. Die Socket-Zeitlimits liegen bei 3 Sekunden für Empfang und 5 Sekunden für Versand. Diese Grenzen gelten pro Vorgang. Eine gesamte Modulabfrage kann länger dauern. Die Empfangsschleife akzeptiert höchstens 256 vollständige Antwortframes je Anfrage.

## Welche Kennungen kommen aus der Datei?

Für einfache Einzelabfragen löst `TagFile::resolve` einen Namen in die Kennung der geladenen Datei auf. Es gibt keine zweite Freigabeliste. `query::validate` erkennt unter anderem Antwortkennungen, bestimmte Parameter und bekannte Stellbefehle. Die Prüfung kann die Wirkung einer neuen Kennung nicht feststellen.

Für Geräte wie BAT oder PVI wählt `query::append` den Container anhand des Namensraums der Kennung. Kanaltypen und Sonderfälle liegen im Programm. Zum Beispiel erwartet `EMS_REQ_GET_SYS_SPECS` auf `0x01000097` die Antwort `0x01800098`. Für die feste JSON-Struktur der Modulabfrage ordnet `json::moduleKey` den Antwortkennungen die Feldnamen zu.

## Warum die Modulabfrage schneller ist

`-m 0` liest zuerst die Modulwerte und `BAT_DCB_COUNT`. Für jeden gemeldeten Zellblock (DCB) folgt nacheinander eine Anfrage mit `BAT_REQ_DCB_INFO`. Ein Modul mit vier Blöcken erfordert damit nach der Anmeldung fünf Anfragen. Der Client geht jeweils direkt nach der bestätigten Antwort weiter. Die frühere feste Wartezeit nach der Anmeldung entfällt.

Beim Lesetest an einem S10 mit vier Blöcken dauerte ein Aufruf auf einem Linux-Rechner rund 5,04 Sekunden mit dem früher installierten Programm und 0,064 Sekunden mit dem überarbeiteten Ablauf. Das war je ein Messlauf ohne SSH-Laufzeit. Netz, Gerät und Anzahl der Blöcke beeinflussen das Ergebnis.

Der Modulindex und der Index des Zellblocks sind verschiedene Felder. Am getesteten S10 kam der Modulindex als UInt16 und der Zellblockindex als Int32 zurück. Die Prüfung vergleicht den vollständigen Wert mit dem angeforderten Index. Ein unpassender oder fehlender Block beendet die Abfrage mit Fehler. Bei `-j` erscheint das Modul erst nach Abschluss als ein JSON-Objekt.

## Schreiben und Bestätigen

Die CLI kann mehrere Einstellungen in einem Frame senden. Leistung und Notstromreserve haben eigene Antwort-Tags. Der Client führt für beide Buch und meldet erst nach Prüfung aller erwarteten Antworten Erfolg. Ein gemeinsamer Frame garantiert keine gemeinsame Ausführung. Ein Stellbefehl wird bei fehlender Antwort nicht automatisch wiederholt.

## Kalender und Rohdaten

`prepareHistory` bestimmt Anfang und Ende über lokale Kalendergrenzen. Die beiden Zeitpunkte werden separat umgerechnet. Damit kann ein Tag 23, 24 oder 25 Stunden haben. Das Abtastintervall bleibt fest. Die [CSV-Beschreibung](CLI.md#csv) erklärt den Endpunkt und die Grenzen der Zuordnung.

## Tests ohne Gerätezugriff

```sh
make test
make sanitize
```

Für `make test` werden ein C++11-Compiler, Make, Python ab 3.8, zlib mit Entwicklungsdateien und die Zeitzonendaten für `Europe/Berlin` benötigt. `make sanitize` wiederholt die Tests mit AddressSanitizer und UndefinedBehaviorSanitizer.

- [Protokolltests](../tests/check_protocol.cpp) prüfen Längen, Speicherverwaltung, verschachtelte Werte und CRC32 gegen zlib.
- [Socket-Test](../tests/check_socket.cpp) prüft Datentransfer und Verbindungsende über ein lokales Socket-Paar.
- [CLI-Tests](../tests/check_cli.py) verwenden beim Linken den [Simulator](../tests/offline_socket.cpp) anstelle des TCP-Codes. Der Simulator prüft die Anfragen und liefert auch unvollständige oder abweichende Antworten.

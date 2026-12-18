# Offline-Tests

Im Projektstamm führt `make test` die Protokoll-, Socket- und CLI-Tests aus. `make sanitize` wiederholt sie mit ASan und UBSan. `make test-energylink` prüft optional die Anbindung an einen separaten EnergyLink-Checkout.

Die Testdaten sind vollständig synthetisch. Die Testprogramme entfernen eventuell gesetzte E3/DC-Anmeldevariablen aus der Umgebung der aufgerufenen CLI. `fixture.config` gehört ausschließlich zum Simulator.

[Build und Abhängigkeiten](../docs/BUILDING.md) · [Testaufbau](../docs/ARCHITECTURE.md#tests-ohne-gerätezugriff) · [Integration](../docs/ENERGYLINK.md#integration-ohne-anlage-testen)

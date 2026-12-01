# Änderungen

## 1.0.1

- **Standort-Genauigkeit einstellbar** (3–6 Nachkommastellen, Eintrag „Ortsnetz Standort-Genauigkeit“,
  YAML `location_precision:`). Ab Werk 3 Stellen (ca. 100 m) – vorher wurde immer mit 6 Stellen gesendet.
- „Ortsnetz Konfiguration“ zeigt den Standort so, wie er gesendet wird.
- Neue Beispielkoordinaten (52.425219, 11.203260) in README, Beispiel, Fehlermeldungen und Tests.

## 1.0.0

- Erste Version: Senden an ortsnetz-auslastung.de (API v1), Einstellungen in der Weboberfläche,
  Sensor-Auswahl zur Laufzeit, Min/Max/Mittel, Testmodus, „Jetzt senden“, Ampel und Speicherempfehlung.

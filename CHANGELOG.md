# Änderungen

## 1.0.2

- **Fit für ESPHome 2026.12 und neuer:** Die veraltete Funktion `get_object_id_hash()` (entfällt in ESPHome 2027.6)
  wird nicht mehr direkt verwendet. Die gewählten Sensoren werden jetzt über `get_entity_key()` gemerkt, wo es das gibt.
  Eine bisher gespeicherte Auswahl wird beim ersten Start übernommen und neu abgelegt – es muss nichts neu gewählt werden.
  Der Code baut weiterhin auch mit älteren ESPHome-Versionen.
- README: deutlicher Hinweis, dass die Komponente nur auf dem ESP32 läuft (kein ESP8266), samt Begründung.

## 1.0.1

- **Standort-Genauigkeit einstellbar** (3–6 Nachkommastellen, Eintrag „Ortsnetz Standort-Genauigkeit“,
  YAML `location_precision:`). Ab Werk 3 Stellen (ca. 100 m) – vorher wurde immer mit 6 Stellen gesendet.
- „Ortsnetz Konfiguration“ zeigt den Standort so, wie er gesendet wird.
- Neue Beispielkoordinaten (52.425219, 11.203260) in README, Beispiel, Fehlermeldungen und Tests.

## 1.0.0

- Erste Version: Senden an ortsnetz-auslastung.de (API v1), Einstellungen in der Weboberfläche,
  Sensor-Auswahl zur Laufzeit, Min/Max/Mittel, Testmodus, „Jetzt senden“, Ampel und Speicherempfehlung.

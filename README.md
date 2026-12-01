# ESPHome: Ortsnetz-Auslastung

ESPHome-Komponente, die Spannungsmessungen aus beliebigen Sensoren eines ESP32 an
[ortsnetz-auslastung.de](https://www.ortsnetz-auslastung.de/) sendet. Dort werden freiwillig übermittelte
Netzspannungen und -frequenzen auf einer Karte gezeigt
([Datenerfassung und API](https://github.com/thomaslehmann1234/datenerfassung-ortsnetz-auslastung)).

- Alles ist in der **Weboberfläche von ESPHome bzw. in Home Assistant einstellbar**: Standort, welche Sensoren
  gesendet werden, Ein/Aus. Die Einstellungen bleiben über Neustarts erhalten.
- Die Auswahllisten zeigen **alle Sensoren des Geräts mit passender Einheit** (V, Hz, W/kW, %).
- **Min/Max/Mittel** über das Sendeintervall aus jedem Messwert, z. B. alle 1–2 s bei einem SML-Zähler.
- Senden per HTTPS in einem eigenen Task: Die Hauptschleife (Zähler lesen, UDP …) wird nicht aufgehalten.
- Prüfhilfen: Testmodus, „Jetzt senden“, letzte Übertragung als JSON, Status mit HTTP-Code und Fehlergrund.
- Rückmeldung des Servers: **Ampel** je Phase und **Speicherempfehlung** (laden / entladen / keine), auch für
  Automationen nutzbar.

Gesendet werden nur Zeitstempel, Standort und die gewählten Messwerte, aber keine Zählernummer, keine Zählerstände
und keine Gerätekennung.

## Voraussetzungen

- ESP32 (ESP-IDF oder Arduino), ESPHome 2026.11 oder neuer
- eine `time:`-Quelle (z. B. `sntp`, `homeassistant`) für den UTC-Zeitstempel
- Internetzugang zu `www.ortsnetz-auslastung.de` per HTTPS (Port 443). Liegt das Gerät in einem abgeschotteten
  IoT-VLAN, braucht es dafür eine Freigabe in der Firewall.

## Einbinden

```yaml
external_components:
  - source: github://2nice4u/esphome-ortsnetz-auslastung@v1.0.0
    components: [ortsnetz_auslastung]

ortsnetz_auslastung:
```

Das reicht. Alles Weitere stellst du nach dem Flashen in der Weboberfläche ein (Abschnitt „Konfiguration“).

### Startwerte in der YAML (optional)

Die Werte gelten nur, solange im Gerät noch nichts eingestellt wurde. Praktisch, wenn man mehrere Geräte gleich
einrichtet.

```yaml
ortsnetz_auslastung:
  location: "52.479517, 11.201671"   # Breite, Länge – direkt aus OpenStreetMap/Google kopierbar
  voltage_l1: u_l1                    # IDs vorhandener Sensoren
  voltage_l2: u_l2
  voltage_l3: u_l3
  frequency: netz_f
  # grid_power: leistung_gesamt       # Netzleistung: Bezug +, Einspeisung − (W oder kW)
  # battery_soc: akku_soc             # %
  smartmeter_model: "Logarex LK13BE"  # Hersteller und Modell des Messgeräts
  interval: 300s                      # 300 s = Vorgabe des Projekts (300–3600 s erlaubt)
```

Die Namen der Einträge lassen sich ändern oder ausblenden, z. B. `status: {name: "Ortsnetz", internal: true}`.

## Einträge

| Eintrag | Art | Bedeutung |
|---|---|---|
| Ortsnetz senden | Schalter | Ein/Aus, ab Werk **aus** |
| Ortsnetz Testmodus | Schalter | Messung wird gebaut und angezeigt, aber **nicht** gesendet |
| Ortsnetz Statistik senden | Schalter | Min/Max/Mittel je Spannung und Frequenz mitsenden (Standard an) |
| Ortsnetz jetzt senden | Knopf | sofort eine Messung, höchstens 1× pro Minute (geht auch im Testmodus) |
| Ortsnetz Standort | Text | `52.479517, 11.201671` (auch `52,4795 11,2017`) |
| Ortsnetz Zählermodell | Text | z. B. `Logarex LK13BE`, wird nach Start/Änderung einmal mitgesendet |
| Ortsnetz Spannung L1 / L2 / L3 | Auswahl | Sensor mit Einheit V oder „– keiner –“ (dann `-1`) |
| Ortsnetz Netzfrequenz | Auswahl | Sensor mit Einheit Hz |
| Ortsnetz Netzleistung | Auswahl | Sensor mit W/kW, gesendet wird der Mittelwert über das Intervall |
| Ortsnetz Akku-Ladestand | Auswahl | Sensor mit % |
| Ortsnetz Status | Diagnose | z. B. `202 angenommen · 09:35:17`, `422: …`, `Fehler: keine Verbindung (…)` |
| Ortsnetz Konfiguration | Diagnose | was gerade gilt: Standort, Sensoren, Statistik, Testmodus |
| Ortsnetz letzte Übertragung | Diagnose | das zuletzt gebaute JSON |
| Ortsnetz Ampel | Text | z. B. `gesamt grün · L1 grün · L2 gelb · L3 –` |
| Ortsnetz Speicherempfehlung | Text | `laden`, `entladen` oder `keine` |

Gespeichert wird die Sensor-Auswahl über den Sensornamen. Sie bleibt auch richtig, wenn später Sensoren dazukommen.
Wird ein Sensor umbenannt, muss man ihn neu auswählen.

## Wann wird gesendet?

- Alle 5 Minuten (Vorgabe des Projekts), im festen Raster mit einem festen Versatz je Gerät (7–283 s, aus dem
  Gerätenamen). So senden nicht alle Teilnehmer in derselben Sekunde.
- Nach dem Start bzw. Einschalten wird bis zum Ende des laufenden Fensters gesammelt, dann gesendet. Den Zeitpunkt
  zeigt der Status.
- Gesendet wird nur, wenn die Uhrzeit gestellt ist, ein Standort eingetragen ist und mindestens eine Spannung
  aktuell ist (Wert jünger als 60 s, 50–500 V). Fehlende oder unplausible Werte werden weggelassen, nie als 0
  gesendet. Spannungen fehlen als `-1`, so wie es die API verlangt.

## Testen

1. „Ortsnetz Testmodus“ einschalten, Sensoren und Standort wählen, „Ortsnetz jetzt senden“ drücken.
   Unter „Ortsnetz letzte Übertragung“ steht das JSON. Prüfen, ob alle Werte stimmen.
2. Testmodus aus, „Ortsnetz senden“ ein, „Ortsnetz jetzt senden“ drücken. Der Status sollte
   `202 angenommen · …` zeigen, dazu Ampel und Speicherempfehlung.
3. In den Logs (`esphome logs`) steht jede Übertragung mit Antwort (Tag `ortsnetz`).
4. Auf [ortsnetz-auslastung.de](https://www.ortsnetz-auslastung.de/) erscheint der Punkt. Die Karte lädt nur alle
   15 min nach; mit „Jetzt“ siehst du den Stand sofort.

| Status | Bedeutung |
|---|---|
| `aus` | „Ortsnetz senden“ ist aus |
| `sammelt, erster Versand um …` | läuft, wartet auf das Ende des Fensters |
| `202 angenommen · Uhrzeit` | angekommen |
| `422: …` | ein Wert wurde abgelehnt, die Begründung des Servers steht dahinter |
| `403: Standort … gesperrt` | der Betreiber nimmt von diesem Standort nichts an |
| `Fehler: keine Verbindung (…)` | kein Internet, DNS oder Firewall |
| `wartet: …` / `nicht gesendet: …` | Uhrzeit, Standort oder Spannung fehlt |

## Automation mit der Speicherempfehlung (Beispiel)

Direkt auf dem ESP:

```yaml
ortsnetz_auslastung:
  storage_recommendation:
    name: "Ortsnetz Speicherempfehlung"
    on_value:
      - if:
          condition:
            lambda: 'return x == "laden";'
          then:
            - logger.log: "Ortsnetz: Spannung hoch – lieber laden als einspeisen"
```

In Home Assistant als Auslöser: „Zustand von *Ortsnetz Speicherempfehlung* wird `laden`“.

## Beispiel: SML-Zähler (Logarex LK13BE) auf WT32-ETH01

Siehe [examples/sml-zaehler.yaml](examples/sml-zaehler.yaml). Der Zähler liefert Spannung L1–L3
(OBIS 32/52/72.7.0), Frequenz (14.7.0) und Netzleistung (16.7.0).

Ein fertiges Projekt für viele SML- und D0-Zähler mit Web-Dashboard, in dem diese Komponente
per Paket zugeschaltet wird: [esphome-stromzaehler](https://github.com/2nice4u/esphome-stromzaehler).

## Entwicklung

```bash
g++ -std=c++17 -O1 -Wall tests/test_logik.cpp -o /tmp/t && /tmp/t     # Standort, JSON, Antwort, Raster
esphome compile tests/host.yaml                                          # Testbuild auf dem PC (ohne HTTPS)
python3 tests/api_test.py                                                # gegen das laufende Host-Programm
```

Lizenz: MIT

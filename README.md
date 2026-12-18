# ESPHome: Ortsnetz-Auslastung

> # ⚠️ Nur für den ESP32 – nicht für ESP8266 / ESP8285 (z. B. D1 mini, ESP-01S)
>
> **Warum?** Die Netzdaten gehen per **HTTPS** an ortsnetz-auslastung.de. Dafür braucht die Komponente den
> HTTP-Client und das Zertifikatspaket des ESP32 (`esp_http_client`, `esp-crt-bundle`). Beides gibt es auf dem
> ESP8266 nicht, und für eine verschlüsselte Verbindung mit Zertifikatsprüfung reicht dort auch der Arbeitsspeicher
> nicht. Ohne HTTPS könnte der ESP8266 nicht senden, und genau das ist der Zweck der Komponente.
>
> Auf dem ESP8266 bricht die Konfiguration deshalb beim Prüfen mit einer Fehlermeldung ab, noch vor dem Bauen.
> Wer einen ESP8266 hat, lässt diese Komponente weg; ein ESP32 (auch ein günstiger Mini) kann sie nutzen.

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
und keine Gerätekennung. Wie genau der Standort gesendet wird, ist einstellbar (3–6 Nachkommastellen, ab Werk 3 ≈ 100 m),
siehe „Standort-Genauigkeit“.

## Voraussetzungen

- **ESP32** (ESP-IDF oder Arduino) – **kein ESP8266/ESP8285**, siehe Hinweis oben. ESPHome 2026.11 oder neuer (getestet mit 2026.12.1)
- eine `time:`-Quelle (z. B. `sntp`, `homeassistant`) für den UTC-Zeitstempel
- Internetzugang zu `www.ortsnetz-auslastung.de` per HTTPS (Port 443). Liegt das Gerät in einem abgeschotteten
  IoT-VLAN, braucht es dafür eine Freigabe in der Firewall.

## Einbinden

```yaml
external_components:
  - source: github://2nice4u/esphome-ortsnetz-auslastung@v1.0.2
    components: [ortsnetz_auslastung]

ortsnetz_auslastung:
```

Das reicht. Alles Weitere stellst du nach dem Flashen in der Weboberfläche ein (Abschnitt „Konfiguration“).

### Startwerte in der YAML (optional)

Die Werte gelten nur, solange im Gerät noch nichts eingestellt wurde. Praktisch, wenn man mehrere Geräte gleich
einrichtet.

```yaml
ortsnetz_auslastung:
  location: "52.425219, 11.203260"   # Breite, Länge – direkt aus OpenStreetMap/Google kopierbar
  voltage_l1: u_l1                    # IDs vorhandener Sensoren
  voltage_l2: u_l2
  voltage_l3: u_l3
  frequency: netz_f
  # grid_power: leistung_gesamt       # Netzleistung: Bezug +, Einspeisung − (W oder kW)
  # battery_soc: akku_soc             # %
  location_precision: 3               # Nachkommastellen beim Senden: 3 ≈ 100 m … 6 ≈ 0,1 m (Standard 3)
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
| Ortsnetz Standort | Text | `52.425219, 11.203260` (auch `52,4252 11,2033`) |
| Ortsnetz Standort-Genauigkeit | Auswahl | 3–6 Nachkommastellen beim Senden, ab Werk **3** (siehe unten) |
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

## Standort-Genauigkeit

Die Karte auf ortsnetz-auslastung.de ist öffentlich. Gespeichert wird der Standort so genau, wie er eingetragen
wurde; **gesendet** wird er auf die eingestellte Zahl von Nachkommastellen gerundet:

| Stellen | Genauigkeit (bei ca. 52° Breite) | zeigt etwa |
|---|---|---|
| 3 (Standard) | ca. 110 m × 70 m | Straßenzug |
| 4 | ca. 11 m × 7 m | Grundstück |
| 5 | ca. 1,1 m × 0,7 m | Hauswand |
| 6 | ca. 0,1 m | genaue Stelle im Haus |

Ein Ortsnetztrafo versorgt meist einige hundert Meter im Umkreis – für die Auswertung reichen 3 Stellen.
Einstellbar in der Weboberfläche (Eintrag „Ortsnetz Standort-Genauigkeit“) oder als Startwert mit
`location_precision:`. Die Anzeige „Ortsnetz Konfiguration“ zeigt den Standort so, wie er gesendet wird.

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

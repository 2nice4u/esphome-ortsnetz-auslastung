#pragma once
// Reine Logik ohne ESPHome (auch mit g++ allein testbar): Standort lesen, Statistik, JSON bauen, Antwort auswerten.
// API: POST https://www.ortsnetz-auslastung.de/v1/measurements (siehe API.md des Projekts)
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ona {

enum Feld { L1 = 0, L2, L3, FREQ, LEISTUNG, SOC, FELDER };

// "52.425219, 11.203260" / "52.42521912345678,11.203260123456789" / "52,4252 11,2033" (Komma als Dezimalzeichen
// nur, wenn Leerzeichen oder ; trennen). true bei gültigem Standort (nicht 0/0).
inline bool standort_lesen(const std::string &in, double &lat, double &lon) {
  std::string s = in;
  for (char &c : s) if (c == ';' || c == '\t') c = ' ';
  if (s.find('.') != std::string::npos) {
    for (char &c : s) if (c == ',') c = ' ';
  } else {
    if (s.find(' ') == std::string::npos) return false;   // "52,1,11,2" ist nicht eindeutig
    for (char &c : s) if (c == ',') c = '.';
  }
  char rest = 0;
  double a, b;
  if (sscanf(s.c_str(), " %lf %lf %c", &a, &b, &rest) != 2) return false;
  if (!std::isfinite(a) || !std::isfinite(b) || a < -90 || a > 90 || b < -180 || b > 180) return false;
  if (a == 0 && b == 0) return false;
  lat = a; lon = b;
  return true;
}

// Plausibel für die API?
inline bool gueltig(int f, float v) {
  if (!std::isfinite(v)) return false;
  switch (f) {
    case L1: case L2: case L3: return v >= 50 && v <= 500;     // API: > 0 bis 500; 0 V = Phase fehlt
    case FREQ: return v >= 45 && v <= 55;
    case SOC: return v >= 0 && v <= 100;
    default: return true;                                       // Netzleistung: Vorzeichen frei
  }
}

// Werte eines Feldes über das Sendeintervall
struct Stat {
  float letzt = NAN, mn = NAN, mx = NAN; double sum = 0; uint32_t n = 0; uint32_t t_letzt = 0;
  void neu(float v, uint32_t now) {
    letzt = v; t_letzt = now;
    if (!n || v < mn) mn = v;
    if (!n || v > mx) mx = v;
    sum += v; n++;
  }
  void reset() { mn = mx = NAN; sum = 0; n = 0; }       // letzter Wert bleibt (für "frisch")
  float avg() const { return n ? (float) (sum / n) : NAN; }
};

struct Messung {
  bool da[FELDER] = {};            // Sensor ausgewählt und Wert frisch + plausibel
  float wert[FELDER] = {};         // aktueller Wert (Netzleistung: Mittel über das Intervall)
  bool stat[FELDER] = {};          // Min/Max/Mittel vorhanden
  float mn[FELDER] = {}, mx[FELDER] = {}, av[FELDER] = {};
};

inline void json_str(std::string &o, const std::string &s, size_t max) {
  o += '"';
  size_t n = 0;
  for (char c : s) {
    if (n++ >= max) break;
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((unsigned char) c < 0x20) o += ' ';
    else o += c;
  }
  o += '"';
}

// Standort-Genauigkeit: Nachkommastellen 3..6 (bei ca. 52° Breite: 3 ≈ 100 m, 4 ≈ 10 m, 5 ≈ 1 m, 6 ≈ 0,1 m)
static constexpr int STELLEN_MIN = 3, STELLEN_MAX = 6;
inline int stellen_begrenzen(int n) { return n < STELLEN_MIN ? STELLEN_MIN : n > STELLEN_MAX ? STELLEN_MAX : n; }
// Auf n Nachkommastellen runden (für Anzeige und Versand)
inline double runden(double v, int n) {
  double f = std::pow(10.0, stellen_begrenzen(n));
  return std::round(v * f) / f;
}

// observed_at: "2026-12-01T08:35:00Z". modell leer = nicht senden.
inline std::string json_bauen(const char *observed_at, double lat, double lon, const Messung &m, bool mit_stat,
                              const std::string &modell, const std::string &version, int stellen = 6) {
  char b[64];
  std::string o = "{\"observed_at\":\"";
  o += observed_at;
  stellen = stellen_begrenzen(stellen);
  snprintf(b, sizeof(b), "\",\"latitude\":%.*f,\"longitude\":%.*f", stellen, runden(lat, stellen), stellen,
           runden(lon, stellen));
  o += b;
  static const char *const V[3] = {"l1_v", "l2_v", "l3_v"};
  for (int p = 0; p < 3; p++) {
    if (m.da[p]) snprintf(b, sizeof(b), ",\"%s\":%.2f", V[p], m.wert[p]);
    else snprintf(b, sizeof(b), ",\"%s\":-1", V[p]);
    o += b;
  }
  if (m.da[FREQ]) { snprintf(b, sizeof(b), ",\"grid_frequency_hz\":%.3f", m.wert[FREQ]); o += b; }
  if (mit_stat) {
    for (int p = 0; p < 3; p++) if (m.da[p] && m.stat[p]) {
      snprintf(b, sizeof(b), ",\"%s_min\":%.2f,\"%s_max\":%.2f", V[p], m.mn[p], V[p], m.mx[p]); o += b;
      snprintf(b, sizeof(b), ",\"%s_avg\":%.2f", V[p], m.av[p]); o += b;
    }
    if (m.da[FREQ] && m.stat[FREQ]) {
      snprintf(b, sizeof(b), ",\"grid_frequency_hz_min\":%.3f,\"grid_frequency_hz_max\":%.3f", m.mn[FREQ], m.mx[FREQ]); o += b;
      snprintf(b, sizeof(b), ",\"grid_frequency_hz_avg\":%.3f", m.av[FREQ]); o += b;
    }
  }
  if (m.da[LEISTUNG]) { snprintf(b, sizeof(b), ",\"grid_power_w\":%.0f", m.wert[LEISTUNG]); o += b; }
  if (m.da[SOC]) { snprintf(b, sizeof(b), ",\"battery_soc_percent\":%.1f", m.wert[SOC]); o += b; }
  if (!modell.empty()) { o += ",\"smartmeter_model\":"; json_str(o, modell, 120); }
  o += ",\"integration_version\":"; json_str(o, version, 32);
  o += "}";
  return o;
}

// Wert eines Schlüssels "key":"wert" aus der Antwort (einfach, ohne JSON-Bibliothek)
inline std::string antwort_feld(const std::string &body, const char *key) {
  std::string k = std::string("\"") + key + "\"";
  size_t p = body.find(k);
  if (p == std::string::npos) return "";
  p = body.find(':', p + k.size());
  if (p == std::string::npos) return "";
  p = body.find_first_not_of(" \t\r\n", p + 1);
  if (p == std::string::npos || body[p] != '"') return "";
  size_t e = body.find('"', p + 1);
  return e == std::string::npos ? "" : body.substr(p + 1, e - p - 1);
}

inline const char *farbe_de(const std::string &s) {
  if (s == "green") return "grün";
  if (s == "yellow") return "gelb";
  if (s == "red") return "rot";
  if (s == "unavailable") return "nicht verfügbar";
  return s.empty() ? "–" : s.c_str();
}

// "gesamt grün · L1 grün · L2 gelb · L3 –"  (nur aus dem "status"-Objekt)
inline std::string ampel_text(const std::string &body) {
  size_t p = body.find("\"status\"");
  std::string st = p == std::string::npos ? "" : body.substr(p, body.find('}', p) - p);
  if (st.empty()) return "";
  std::string ov = antwort_feld(st, "overall");
  std::string o = std::string("gesamt ") + farbe_de(ov);
  static const char *const K[3] = {"l1", "l2", "l3"};
  for (int i = 0; i < 3; i++) {
    std::string v = antwort_feld(st, K[i]);
    o += std::string(" · L") + char('1' + i) + " " + farbe_de(v);
  }
  return o;
}

inline const char *empfehlung_de(const std::string &s) {
  if (s == "charge") return "laden";
  if (s == "discharge") return "entladen";
  if (s == "none") return "keine";
  return s.empty() ? "–" : s.c_str();
}

// Start des nächsten Sendefensters: Raster aus Intervall (z. B. alle 5 min) + fester Versatz je Gerät (Sekunden),
// damit nicht alle Teilnehmer in derselben Sekunde senden. Rückgabe: Nummer des Fensters, in dem "ts" liegt.
inline uint32_t fenster(uint32_t ts, uint32_t intervall, uint32_t versatz) {
  return ts < versatz ? 0 : (ts - versatz) / intervall;
}

}  // namespace ona

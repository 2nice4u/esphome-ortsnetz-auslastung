// g++ -std=c++17 -O1 -Wall tests/test_logik.cpp -o /tmp/t && /tmp/t
#include "../components/ortsnetz_auslastung/ona_logik.h"
#include <cstdio>
using namespace ona;
static int fehler = 0;
#define PRUEF(x) do { if (!(x)) { printf("FEHLER: %s (Zeile %d)\n", #x, __LINE__); fehler++; } } while (0)

int main() {
  double la = 0, lo = 0;
  // Standort: Formate aus OpenStreetMap / Google / von Hand
  PRUEF(standort_lesen("52.47951743922771,11.201670545850124", la, lo) && la > 52.4795 && la < 52.4796 && lo > 11.2016 && lo < 11.2017);
  PRUEF(standort_lesen("52.479517, 11.201671", la, lo));
  PRUEF(standort_lesen(" 52.479517 ; 11.201671 ", la, lo));
  PRUEF(standort_lesen("52,479517 11,201671", la, lo) && la > 52.47 && lo > 11.2);
  PRUEF(standort_lesen("-33.86, 151.21", la, lo) && la < 0);
  PRUEF(!standort_lesen("52,4,11,2", la, lo));
  PRUEF(!standort_lesen("Quatsch", la, lo));
  PRUEF(!standort_lesen("", la, lo));
  PRUEF(!standort_lesen("0, 0", la, lo));
  PRUEF(!standort_lesen("95.0, 11.0", la, lo));
  PRUEF(!standort_lesen("52.1, 11.2, 3", la, lo));
  // Plausibilität
  PRUEF(gueltig(L1, 231.4f) && !gueltig(L1, 0) && !gueltig(L2, 600) && !gueltig(L3, NAN));
  PRUEF(gueltig(FREQ, 50.01f) && !gueltig(FREQ, 5.0f));
  PRUEF(gueltig(LEISTUNG, -3500) && gueltig(SOC, 0) && !gueltig(SOC, 101));
  // Statistik
  Stat s; s.neu(230, 1); s.neu(232, 2); s.neu(231, 3);
  PRUEF(s.mn == 230 && s.mx == 232 && s.avg() > 230.99f && s.avg() < 231.01f && s.letzt == 231);
  s.reset(); PRUEF(s.n == 0 && s.letzt == 231);
  // JSON
  Messung m;
  m.da[L1] = true; m.wert[L1] = 231.4f; m.stat[L1] = true; m.mn[L1] = 229.1f; m.mx[L1] = 234.0f; m.av[L1] = 231.2f;
  m.da[FREQ] = true; m.wert[FREQ] = 50.012f;
  m.da[LEISTUNG] = true; m.wert[LEISTUNG] = -350.4f;
  std::string j = json_bauen("2026-12-01T08:35:00Z", 52.479517, 11.201671, m, true, "Logarex \"LK13BE\"", "esphome-1.0.0");
  printf("%s\n", j.c_str());
  PRUEF(j.find("\"l1_v\":231.40") != std::string::npos);
  PRUEF(j.find("\"l2_v\":-1") != std::string::npos && j.find("\"l3_v\":-1") != std::string::npos);
  PRUEF(j.find("\"l1_v_min\":229.10,\"l1_v_max\":234.00,\"l1_v_avg\":231.20") != std::string::npos);
  PRUEF(j.find("grid_frequency_hz_min") == std::string::npos);   // keine Statistik vorhanden
  PRUEF(j.find("\"grid_power_w\":-350") != std::string::npos);
  PRUEF(j.find("\"smartmeter_model\":\"Logarex \\\"LK13BE\\\"\"") != std::string::npos);
  PRUEF(j.find("battery") == std::string::npos);
  std::string j2 = json_bauen("2026-12-01T08:35:00Z", 52.5, 11.2, m, false, "", "x");
  PRUEF(j2.find("_min") == std::string::npos && j2.find("smartmeter_model") == std::string::npos);
  // Antwort
  std::string body = R"({"accepted":true,"created":true,"status":{"l1":"green","l2":"yellow","l3":"unavailable","overall":"yellow"},"storage_recommendation":"charge","redispatch":{"active":null}})";
  PRUEF(ampel_text(body) == "gesamt gelb · L1 grün · L2 gelb · L3 nicht verfügbar");
  std::string e = antwort_feld(body, "storage_recommendation");
  PRUEF(std::string(empfehlung_de(e)) == "laden");
  PRUEF(ampel_text("{\"detail\":\"x\"}").empty());
  // Sendefenster: alle 300 s, Versatz 66 s
  PRUEF(fenster(1000, 300, 66) == 3 && fenster(1265, 300, 66) == 3 && fenster(1266, 300, 66) == 4);
  if (fehler) return 1;
  printf("alles ok\n");
  return 0;
}

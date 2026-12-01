#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/components/button/button.h"
#include "esphome/components/select/select.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text/text.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"

#include "ona_logik.h"

#ifdef USE_ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace esphome::ortsnetz_auslastung {

class OrtsnetzAuslastung;

// Auswahlliste "welcher Sensor für dieses Feld" – Einträge werden beim Start aus allen Sensoren mit passender Einheit gebaut
class FeldSelect : public select::Select, public Parented<OrtsnetzAuslastung> {
 public:
  void set_feld(int f) { this->feld_ = f; }
 protected:
  void control(size_t index) override;
  int feld_ = 0;
};

// Auswahlliste Standort-Genauigkeit (Index 0..3 = 3..6 Nachkommastellen)
class GenauSelect : public select::Select, public Parented<OrtsnetzAuslastung> {
 protected:
  void control(size_t index) override;
};

class OnaSwitch : public switch_::Switch, public Parented<OrtsnetzAuslastung> {
 protected:
  void write_state(bool state) override;
};

// art 0 = Standort, 1 = Zählermodell
class OnaText : public text::Text, public Parented<OrtsnetzAuslastung> {
 public:
  void set_art(int a) { this->art_ = a; }
 protected:
  void control(const std::string &value) override;
  int art_ = 0;
};

class JetztButton : public button::Button, public Parented<OrtsnetzAuslastung> {
 protected:
  void press_action() override;
};

class OrtsnetzAuslastung : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_time(time::RealTimeClock *t) { this->time_ = t; }
  void set_interval_s(uint32_t s) { this->intervall_ = s; }
  void set_version(const char *v) { this->version_ = v; }
  void set_default_location(const char *s) { this->default_standort_ = s; }
  void set_default_model(const char *s) { this->default_modell_ = s; }
  void set_select(int f, FeldSelect *s) { this->sel_[f] = s; }
  void set_default_sensor(int f, sensor::Sensor *s) { this->default_sensor_[f] = s; }
  void set_enable(OnaSwitch *s) { this->sw_ein_ = s; }
  void set_test(OnaSwitch *s) { this->sw_test_ = s; }
  void set_stats(OnaSwitch *s) { this->sw_stat_ = s; }
  void set_location_text(OnaText *t) { this->txt_standort_ = t; }
  void set_model_text(OnaText *t) { this->txt_modell_ = t; }
  void set_status_sensor(text_sensor::TextSensor *s) { this->ts_status_ = s; }
  void set_config_sensor(text_sensor::TextSensor *s) { this->ts_config_ = s; }
  void set_payload_sensor(text_sensor::TextSensor *s) { this->ts_payload_ = s; }
  void set_ampel_sensor(text_sensor::TextSensor *s) { this->ts_ampel_ = s; }
  void set_empfehlung_sensor(text_sensor::TextSensor *s) { this->ts_empf_ = s; }
  void set_genau_select(GenauSelect *s) { this->sel_genau_ = s; }
  void set_default_precision(int n) { this->stellen_ = ona::stellen_begrenzen(n); }

  // von den Einträgen
  void auswahl(int f, size_t index);
  void schalter(OnaSwitch *s, bool state);
  void text_geaendert(int art, const std::string &value);
  void jetzt_senden();
  void genauigkeit(size_t index);

 protected:
  void kandidaten_bauen_();
  void wert_(int f, size_t i, float v);
  void config_melden_();
  void status_(const std::string &s);
  bool senden_(bool von_hand);
  void ergebnis_auswerten_();
  std::string uhrzeit_();
  std::string naechster_versand_(ESPTime &utc);

  time::RealTimeClock *time_{nullptr};
  uint32_t intervall_{300}, versatz_{0};
  const char *version_{"esphome"};
  std::string default_standort_, default_modell_;
  FeldSelect *sel_[ona::FELDER]{};
  sensor::Sensor *default_sensor_[ona::FELDER]{};
  OnaSwitch *sw_ein_{nullptr}, *sw_test_{nullptr}, *sw_stat_{nullptr};
  OnaText *txt_standort_{nullptr}, *txt_modell_{nullptr};
  text_sensor::TextSensor *ts_status_{nullptr}, *ts_config_{nullptr}, *ts_payload_{nullptr}, *ts_ampel_{nullptr},
      *ts_empf_{nullptr};

  // Auswahl: Kandidaten je Feld (Index 0 = keiner), gewählter Index, Statistik
  std::vector<sensor::Sensor *> kand_[ona::FELDER];
  std::vector<std::string> namen_[ona::FELDER];
  size_t gewaehlt_[ona::FELDER]{};
  ona::Stat stat_[ona::FELDER];
  ESPPreferenceObject pref_sel_[ona::FELDER];
  ESPPreferenceObject pref_standort_, pref_modell_, pref_genau_;
  GenauSelect *sel_genau_{nullptr};
  int stellen_{3};                 // Nachkommastellen des gesendeten Standorts

  bool standort_ok_{false};
  double lat_{0}, lon_{0};
  std::string modell_;
  bool modell_senden_{true};       // nach dem Start und nach Änderung einmal mitsenden
  uint32_t letztes_fenster_{UINT32_MAX};
  uint32_t letzt_von_hand_{0};
  bool von_hand_offen_{false};
  std::string warte_grund_;

  // HTTP im eigenen Task (blockiert die Hauptschleife nicht)
  std::mutex mtx_;
  std::string tx_body_;            // zu senden (vom Haupt-Task gesetzt)
  bool tx_offen_{false};           // Auftrag liegt an
  bool rx_fertig_{false};          // Ergebnis liegt vor
  int rx_code_{0};
  std::string rx_body_, rx_fehler_;
  bool rx_modell_dabei_{false};
#ifdef USE_ESP32
  TaskHandle_t task_{nullptr};
  static void task_fn_(void *arg);
#endif
  void http_post_(const std::string &body, int &code, std::string &antwort, std::string &fehler);
};

}  // namespace esphome::ortsnetz_auslastung

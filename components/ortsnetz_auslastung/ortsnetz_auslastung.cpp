#include "ortsnetz_auslastung.h"

#include <cinttypes>
#include <cstring>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#ifdef USE_ESP32
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#endif

namespace esphome::ortsnetz_auslastung {

static const char *const TAG = "ortsnetz";
static const char *const URL = "https://www.ortsnetz-auslastung.de/v1/measurements";
static const char *const KEINER = "– keiner –";
static constexpr uint32_t FRISCH_MS = 60000;       // ältere Sensorwerte gelten als fehlend
static constexpr uint32_t VON_HAND_SPERRE_MS = 60000;

// Schlüssel einer Entität für die gespeicherte Sensor-Auswahl.
// Ab ESPHome 2026.12 gibt es get_entity_key(); get_object_id_hash() ist dort veraltet (entfällt 2027.6).
// Beide Aufrufe werden nur übersetzt, wenn es sie gibt – so baut der Code mit alten und neuen ESPHome-Versionen.
template<typename T> static auto ona_schluessel_(T *e, int) -> decltype(e->get_entity_key()) { return e->get_entity_key(); }
template<typename T> static uint32_t ona_schluessel_(T *e, long) { return e->get_object_id_hash(); }
// Früher gespeicherter Wert (alter Hash) – nur zum Übernehmen der bisherigen Auswahl, 0 wenn es ihn nicht mehr gibt.
template<typename T> static auto ona_alt_(T *e, int) -> decltype(e->get_object_id_hash()) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
  return e->get_object_id_hash();
#pragma GCC diagnostic pop
}
template<typename T> static uint32_t ona_alt_(T *, long) { return 0; }

// Einheiten je Feld (Netzleistung auch kW, wird umgerechnet)
static bool einheit_passt(int f, const std::string &u) {
  switch (f) {
    case ona::L1: case ona::L2: case ona::L3: return u == "V";
    case ona::FREQ: return u == "Hz";
    case ona::LEISTUNG: return u == "W" || u == "kW";
    case ona::SOC: return u == "%";
    default: return false;
  }
}
static const char *const FELD_KURZ[ona::FELDER] = {"L1", "L2", "L3", "f", "P", "SoC"};

// Speicherplatz für eine Zeichenkette im Flash (NVS)
struct Txt64 { char s[64]; };
struct Txt128 { char s[128]; };

void FeldSelect::control(size_t index) { this->parent_->auswahl(this->feld_, index); }
void GenauSelect::control(size_t index) { this->parent_->genauigkeit(index); }
void OnaSwitch::write_state(bool state) { this->parent_->schalter(this, state); }
void OnaText::control(const std::string &value) { this->parent_->text_geaendert(this->art_, value); }
void JetztButton::press_action() { this->parent_->jetzt_senden(); }

static std::string name_von(EntityBase *e) {
  char buf[ENTITY_NAME_BUF_SIZE];
  StringRef r = e->get_name_to(std::span<char, ENTITY_NAME_BUF_SIZE>(buf));
  return std::string(r.c_str(), r.size());
}

void OrtsnetzAuslastung::setup() {
  // Versatz im 5-min-Raster je Gerät (aus dem Gerätenamen, also fest): 7..283 s
  this->versatz_ = 7 + fnv1_hash(App.get_name().c_str()) % (this->intervall_ - 17);

  this->kandidaten_bauen_();

  // Standort und Modell: gespeicherter Wert, sonst Startwert aus der YAML
  this->pref_standort_ = global_preferences->make_preference<Txt64>(fnv1_hash("ona_standort"), true);
  this->pref_modell_ = global_preferences->make_preference<Txt128>(fnv1_hash("ona_modell"), true);
  Txt64 t64{};
  std::string st = this->default_standort_;
  if (this->pref_standort_.load(&t64)) { t64.s[63] = 0; st = t64.s; }
  this->standort_ok_ = ona::standort_lesen(st, this->lat_, this->lon_);
  if (this->txt_standort_) this->txt_standort_->publish_state(st);
  Txt128 t128{};
  this->modell_ = this->default_modell_;
  if (this->pref_modell_.load(&t128)) { t128.s[127] = 0; this->modell_ = t128.s; }
  if (this->txt_modell_) this->txt_modell_->publish_state(this->modell_);

  // Standort-Genauigkeit: gespeicherter Wert, sonst Startwert aus der YAML (Standard 3 Stellen)
  this->pref_genau_ = global_preferences->make_preference<uint32_t>(fnv1_hash("ona_genau"), true);
  uint32_t g = 0;
  if (this->pref_genau_.load(&g)) this->stellen_ = ona::stellen_begrenzen((int) g);
  if (this->sel_genau_) this->sel_genau_->publish_state(this->stellen_ - ona::STELLEN_MIN);

  for (OnaSwitch *s : {this->sw_ein_, this->sw_test_, this->sw_stat_}) {
    if (!s) continue;
    auto init = s->get_initial_state_with_restore_mode();
    s->publish_state(init.has_value() ? *init : false);
  }

#ifdef USE_ESP32
  xTaskCreate(task_fn_, "ortsnetz", 8192, this, 1, &this->task_);   // TLS-Handshake braucht Stack
#endif
  this->config_melden_();
  this->status_(this->sw_ein_ && this->sw_ein_->state ? "wartet auf das erste Sendefenster" : "aus");
}

// Alle Sensoren mit passender Einheit als Auswahl anbieten. Gespeichert wird der Objekt-Hash (aus dem Namen),
// damit die Auswahl auch stimmt, wenn später Sensoren dazukommen.
void OrtsnetzAuslastung::kandidaten_bauen_() {
  for (int f = 0; f < ona::FELDER; f++) {
    auto &k = this->kand_[f];
    auto &n = this->namen_[f];
    k.clear(); n.clear();
    k.push_back(nullptr); n.emplace_back(KEINER);
#ifdef USE_SENSOR
    for (sensor::Sensor *s : App.get_sensors()) {
      std::string u(s->get_unit_of_measurement_ref().c_str(), s->get_unit_of_measurement_ref().size());
      if (!einheit_passt(f, u)) continue;
      k.push_back(s);
      n.push_back(name_von(s) + (s->is_internal() ? " (intern)" : ""));
    }
#endif
    if (!this->sel_[f]) continue;
    FixedVector<const char *> opt;
    opt.init(n.size());
    for (auto &x : n) opt.push_back(x.c_str());
    this->sel_[f]->traits.set_options(opt);

    // Auswahl laden
    this->pref_sel_[f] = global_preferences->make_preference<uint32_t>(fnv1_hash("ona_sel") + f, true);
    uint32_t h = 0;
    bool geladen = this->pref_sel_[f].load(&h);
    size_t idx = 0;
    if (geladen) {
      for (size_t i = 1; i < k.size(); i++) if (ona_schluessel_(k[i], 0) == h) idx = i;
      if (!idx) {  // bisher gespeicherte Auswahl (alter Hash) übernehmen und neu abspeichern
        for (size_t i = 1; i < k.size(); i++) if (h != 0 && ona_alt_(k[i], 0) == h) idx = i;
        if (idx) { uint32_t neu = ona_schluessel_(k[idx], 0); this->pref_sel_[f].save(&neu); }
      }
    } else if (this->default_sensor_[f]) {
      for (size_t i = 1; i < k.size(); i++) if (k[i] == this->default_sensor_[f]) idx = i;
    }
    this->gewaehlt_[f] = idx;
    this->sel_[f]->publish_state(idx);

    for (size_t i = 1; i < k.size(); i++) {
      k[i]->add_on_state_callback([this, f, i](float v) { this->wert_(f, i, v); });
    }
  }
}

void OrtsnetzAuslastung::wert_(int f, size_t i, float v) {
  if (this->gewaehlt_[f] != i || !std::isfinite(v)) return;
  if (f == ona::LEISTUNG) {
    StringRef u = this->kand_[f][i]->get_unit_of_measurement_ref();
    if (u.size() == 2 && u.c_str()[0] == 'k') v *= 1000.0f;
  }
  if (!ona::gueltig(f, v)) return;
  this->stat_[f].neu(v, millis());
}

void OrtsnetzAuslastung::auswahl(int f, size_t index) {
  if (f < 0 || f >= ona::FELDER || index >= this->kand_[f].size()) return;
  this->gewaehlt_[f] = index;
  this->stat_[f] = ona::Stat();
  uint32_t h = index ? ona_schluessel_(this->kand_[f][index], 0) : 0;
  this->pref_sel_[f].save(&h);
  this->sel_[f]->publish_state(index);
  ESP_LOGI(TAG, "%s: %s", FELD_KURZ[f], this->namen_[f][index].c_str());
  this->config_melden_();
}

void OrtsnetzAuslastung::schalter(OnaSwitch *s, bool state) {
  s->publish_state(state);
  if (s == this->sw_ein_) {
    this->status_(state ? "wartet auf das nächste Sendefenster" : "aus");
    if (state) { this->modell_senden_ = true; this->letztes_fenster_ = UINT32_MAX; }
  }
  this->config_melden_();
}

void OrtsnetzAuslastung::text_geaendert(int art, const std::string &value) {
  if (art == 0) {
    double la, lo;
    if (!ona::standort_lesen(value, la, lo)) {
      // bisherigen Standort behalten, Eingabe verwerfen
      this->status_("Standort „" + value.substr(0, 40) + "“ ungültig – bisheriger bleibt. Format: 52.425219, 11.203260");
      if (this->txt_standort_) {
        char b[48] = "";
        if (this->standort_ok_) snprintf(b, sizeof(b), "%.6f, %.6f", this->lat_, this->lon_);
        this->txt_standort_->publish_state(b);
      }
      return;
    }
    this->lat_ = la; this->lon_ = lo; this->standort_ok_ = true;
    char b[48];
    snprintf(b, sizeof(b), "%.6f, %.6f", la, lo);
    Txt64 t{}; strncpy(t.s, b, sizeof(t.s) - 1);
    this->pref_standort_.save(&t);
    if (this->txt_standort_) this->txt_standort_->publish_state(b);
    this->modell_senden_ = true;       // Standortangaben nach einem Wechsel erneut senden (API)
  } else {
    this->modell_ = value.substr(0, 120);
    Txt128 t{}; strncpy(t.s, this->modell_.c_str(), sizeof(t.s) - 1);
    this->pref_modell_.save(&t);
    if (this->txt_modell_) this->txt_modell_->publish_state(this->modell_);
    this->modell_senden_ = true;
  }
  this->config_melden_();
}

void OrtsnetzAuslastung::jetzt_senden() { this->von_hand_offen_ = true; }

void OrtsnetzAuslastung::genauigkeit(size_t index) {
  int n = ona::stellen_begrenzen(ona::STELLEN_MIN + (int) index);
  this->stellen_ = n;
  uint32_t g = n;
  this->pref_genau_.save(&g);
  if (this->sel_genau_) this->sel_genau_->publish_state(n - ona::STELLEN_MIN);
  ESP_LOGI(TAG, "Standort-Genauigkeit: %d Nachkommastellen", n);
  this->modell_senden_ = true;       // Standortangaben nach einer Änderung erneut senden
  this->config_melden_();
}

void OrtsnetzAuslastung::config_melden_() {
  if (!this->ts_config_) return;
  std::string c;
  char b[48];
  if (this->standort_ok_) {
    int n = this->stellen_;
    snprintf(b, sizeof(b), "%.*f, %.*f (%d Stellen)", n, ona::runden(this->lat_, n), n, ona::runden(this->lon_, n), n);
    c = b;
  } else {
    c = "kein Standort";
  }
  for (int f = 0; f < ona::FELDER; f++) {
    c += std::string(" · ") + FELD_KURZ[f] + ": ";
    c += this->gewaehlt_[f] ? this->namen_[f][this->gewaehlt_[f]] : "–";
  }
  c += this->sw_stat_ && this->sw_stat_->state ? " · Statistik an" : " · Statistik aus";
  if (this->sw_test_ && this->sw_test_->state) c += " · TESTMODUS";
  if (this->ts_config_->state != c) this->ts_config_->publish_state(c);
}

void OrtsnetzAuslastung::status_(const std::string &s) {
  if (this->ts_status_ && this->ts_status_->state != s) this->ts_status_->publish_state(s);
}

std::string OrtsnetzAuslastung::uhrzeit_() {
  ESPTime t = this->time_->now();
  if (!t.is_valid()) return "";
  char b[12];
  snprintf(b, sizeof(b), "%02u:%02u:%02u", (unsigned) t.hour, (unsigned) t.minute, (unsigned) t.second);
  return b;
}

void OrtsnetzAuslastung::loop() {
  this->ergebnis_auswerten_();

  const bool ein = this->sw_ein_ && this->sw_ein_->state;
  const uint32_t now = millis();

  // von Hand: höchstens einmal pro Minute; geht auch, wenn "senden" aus ist, aber nur im Testmodus
  if (this->von_hand_offen_) {
    this->von_hand_offen_ = false;
    bool test = this->sw_test_ && this->sw_test_->state;
    if (!ein && !test) this->status_("„Ortsnetz senden“ ist aus (oder Testmodus einschalten)");
    else if (this->letzt_von_hand_ && now - this->letzt_von_hand_ < VON_HAND_SPERRE_MS)
      this->status_("„Jetzt senden“ höchstens einmal pro Minute");
    else if (this->senden_(true)) this->letzt_von_hand_ = now;
  }

  if (!ein) return;
  ESPTime t = this->time_->utcnow();
  if (!t.is_valid()) { this->status_("wartet: Uhrzeit noch nicht gestellt"); return; }
  uint32_t fn = ona::fenster((uint32_t) t.timestamp, this->intervall_, this->versatz_);
  if (fn == this->letztes_fenster_) return;
  bool erstes = this->letztes_fenster_ == UINT32_MAX;
  this->letztes_fenster_ = fn;
  if (erstes) {            // nach dem Start bzw. Einschalten: ab jetzt sammeln, gesendet wird am Ende des Fensters
    for (auto &s : this->stat_) s.reset();
    this->status_("sammelt, erster Versand um " + this->naechster_versand_(t));
    return;
  }
  if (!this->senden_(false)) for (auto &s : this->stat_) s.reset();   // auch ohne Versand neues Intervall beginnen
}

std::string OrtsnetzAuslastung::naechster_versand_(ESPTime &utc) {
  uint32_t ts = (uint32_t) utc.timestamp;
  uint32_t n = (ona::fenster(ts, this->intervall_, this->versatz_) + 1) * this->intervall_ + this->versatz_;
  ESPTime t = ESPTime::from_epoch_local(n);
  char b[12];
  snprintf(b, sizeof(b), "%02u:%02u:%02u", (unsigned) t.hour, (unsigned) t.minute, (unsigned) t.second);
  return b;
}

// Messung bauen und an den HTTP-Task geben (oder im Testmodus nur anzeigen). true = ausgelöst
bool OrtsnetzAuslastung::senden_(bool von_hand) {
  if (!this->standort_ok_) { this->status_("wartet: kein Standort eingetragen"); return false; }
  ESPTime t = this->time_->utcnow();
  if (!t.is_valid()) { this->status_("wartet: Uhrzeit noch nicht gestellt"); return false; }
  {
    std::lock_guard<std::mutex> lk(this->mtx_);
    if (this->tx_offen_) { this->status_("vorige Übertragung läuft noch"); return false; }
  }
  const uint32_t now = millis();
  ona::Messung m;
  bool spannung = false;
  for (int f = 0; f < ona::FELDER; f++) {
    ona::Stat &s = this->stat_[f];
    if (!this->gewaehlt_[f] || !s.t_letzt || now - s.t_letzt > FRISCH_MS || !std::isfinite(s.letzt)) continue;
    m.da[f] = true;
    m.wert[f] = (f == ona::LEISTUNG && s.n) ? s.avg() : s.letzt;   // Netzleistung: Mittel über das Intervall
    if (s.n >= 2) { m.stat[f] = true; m.mn[f] = s.mn; m.mx[f] = s.mx; m.av[f] = s.avg(); }
    if (f <= ona::L3) spannung = true;
  }
  if (!spannung) { this->status_("nicht gesendet: keine aktuelle Spannung (Sensoren gewählt?)"); return false; }

  char ts[24];
  t.strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ");
  const bool mit_modell = this->modell_senden_ && !this->modell_.empty();
  std::string body = ona::json_bauen(ts, this->lat_, this->lon_, m, this->sw_stat_ && this->sw_stat_->state,
                                     mit_modell ? this->modell_ : std::string(), this->version_, this->stellen_);
  for (auto &s : this->stat_) s.reset();
  if (this->ts_payload_) this->ts_payload_->publish_state(body);

  if (this->sw_test_ && this->sw_test_->state) {
    ESP_LOGI(TAG, "Testmodus, nicht gesendet: %s", body.c_str());
    this->status_("Testmodus – nicht gesendet · " + this->uhrzeit_());
    return true;
  }
  ESP_LOGI(TAG, "sende%s: %s", von_hand ? " (von Hand)" : "", body.c_str());
  this->status_("sende …");
#ifdef USE_ESP32
  {
    std::lock_guard<std::mutex> lk(this->mtx_);
    this->tx_body_ = body;
    this->tx_offen_ = true;
    this->rx_modell_dabei_ = mit_modell;
  }
  if (this->task_) xTaskNotifyGive(this->task_);
#else
  this->status_("nur auf dem ESP32 – nicht gesendet");
#endif
  return true;
}

#ifdef USE_ESP32
void OrtsnetzAuslastung::task_fn_(void *arg) {
  auto *self = static_cast<OrtsnetzAuslastung *>(arg);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    std::string body;
    {
      std::lock_guard<std::mutex> lk(self->mtx_);
      if (!self->tx_offen_) continue;
      body = self->tx_body_;
    }
    int code = 0;
    std::string antwort, fehler;
    self->http_post_(body, code, antwort, fehler);
    std::lock_guard<std::mutex> lk(self->mtx_);
    self->rx_code_ = code;
    self->rx_body_ = antwort;
    self->rx_fehler_ = fehler;
    self->rx_fertig_ = true;
    self->tx_offen_ = false;
  }
}

void OrtsnetzAuslastung::http_post_(const std::string &body, int &code, std::string &antwort, std::string &fehler) {
  esp_http_client_config_t cfg = {};
  cfg.url = URL;
  cfg.method = HTTP_METHOD_POST;
  cfg.timeout_ms = 15000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.disable_auto_redirect = true;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (!c) { fehler = "HTTP-Client nicht verfügbar"; return; }
  esp_http_client_set_header(c, "Content-Type", "application/json");
  esp_http_client_set_header(c, "User-Agent", "esphome-ortsnetz-auslastung");
  esp_err_t e = esp_http_client_open(c, body.size());
  if (e != ESP_OK) {
    fehler = std::string("keine Verbindung (") + esp_err_to_name(e) + ")";
    esp_http_client_cleanup(c);
    return;
  }
  int w = esp_http_client_write(c, body.data(), body.size());
  if (w < 0 || (size_t) w != body.size()) {
    fehler = "Senden abgebrochen";
  } else {
    esp_http_client_fetch_headers(c);
    code = esp_http_client_get_status_code(c);
    char buf[256];
    int n;
    while (antwort.size() < 2048 && (n = esp_http_client_read(c, buf, sizeof(buf))) > 0) antwort.append(buf, n);
  }
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
}
#else
void OrtsnetzAuslastung::http_post_(const std::string &, int &, std::string &, std::string &fehler) {
  fehler = "nur auf dem ESP32";
}
#endif

void OrtsnetzAuslastung::ergebnis_auswerten_() {
  int code;
  std::string body, fehler;
  bool modell;
  {
    std::lock_guard<std::mutex> lk(this->mtx_);
    if (!this->rx_fertig_) return;
    this->rx_fertig_ = false;
    code = this->rx_code_;
    body = std::move(this->rx_body_);
    fehler = std::move(this->rx_fehler_);
    modell = this->rx_modell_dabei_;
  }
  const std::string zeit = this->uhrzeit_();
  if (!fehler.empty()) {
    ESP_LOGW(TAG, "Fehler: %s", fehler.c_str());
    this->status_("Fehler: " + fehler + " · " + zeit);
    return;
  }
  ESP_LOGI(TAG, "Antwort %d: %s", code, body.c_str());
  if (code == 200 || code == 201 || code == 202) {
    if (modell) this->modell_senden_ = false;
    this->status_(std::to_string(code) + " angenommen · " + zeit);
    std::string a = ona::ampel_text(body);
    if (this->ts_ampel_ && !a.empty()) this->ts_ampel_->publish_state(a);
    std::string e = ona::antwort_feld(body, "storage_recommendation");
    if (this->ts_empf_ && !e.empty()) this->ts_empf_->publish_state(ona::empfehlung_de(e));
  } else if (code == 403) {
    this->status_("403: Standort für die Annahme gesperrt · " + zeit);
  } else {
    std::string kurz = body.substr(0, 160);
    for (char &ch : kurz) if (ch == '\n' || ch == '\r') ch = ' ';
    this->status_(std::to_string(code) + ": " + kurz + " · " + zeit);
  }
}

void OrtsnetzAuslastung::dump_config() {
  ESP_LOGCONFIG(TAG, "Ortsnetz-Auslastung:");
  ESP_LOGCONFIG(TAG, "  Intervall: %" PRIu32 " s, Versatz %" PRIu32 " s", this->intervall_, this->versatz_);
  ESP_LOGCONFIG(TAG, "  Standort: %s", this->standort_ok_ ? "gesetzt" : "fehlt");
  for (int f = 0; f < ona::FELDER; f++)
    ESP_LOGCONFIG(TAG, "  %s: %s", FELD_KURZ[f], this->namen_[f].empty() ? "-" : this->namen_[f][this->gewaehlt_[f]].c_str());
}

}  // namespace esphome::ortsnetz_auslastung

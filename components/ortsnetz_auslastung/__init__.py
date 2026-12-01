"""ESPHome-Komponente: Spannungsmessungen an ortsnetz-auslastung.de senden.

Alle Einstellungen (Standort, Sensoren, Ein/Aus) sind zur Laufzeit in der Weboberfläche / Home Assistant
änderbar und bleiben über Neustarts erhalten. Angaben in der YAML gelten nur als Startwerte.
API: https://github.com/thomaslehmann1234/datenerfassung-ortsnetz-auslastung/blob/main/API.md
"""

import esphome.codegen as cg
from esphome.components import button, select, sensor, switch, text, text_sensor, time
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    CONF_INTERVAL,
    CONF_NAME,
    CONF_TIME_ID,
    ENTITY_CATEGORY_CONFIG,
    ENTITY_CATEGORY_DIAGNOSTIC,
)
from esphome.core import CORE

CODEOWNERS = ["@2nice4u"]
DEPENDENCIES = ["network"]
AUTO_LOAD = ["sensor", "switch", "select", "text", "text_sensor", "button"]

ona_ns = cg.esphome_ns.namespace("ortsnetz_auslastung")
Ortsnetz = ona_ns.class_("OrtsnetzAuslastung", cg.Component)
FeldSelect = ona_ns.class_("FeldSelect", select.Select)
GenauSelect = ona_ns.class_("GenauSelect", select.Select)
OnaSwitch = ona_ns.class_("OnaSwitch", switch.Switch)
OnaText = ona_ns.class_("OnaText", text.Text)
JetztButton = ona_ns.class_("JetztButton", button.Button)

VERSION = "1.0.1"

# Messfelder: Schlüssel in der YAML, Index in C++, Name der Auswahlliste, Symbol
FELDER = [
    ("voltage_l1", 0, "Ortsnetz Spannung L1", "mdi:sine-wave"),
    ("voltage_l2", 1, "Ortsnetz Spannung L2", "mdi:sine-wave"),
    ("voltage_l3", 2, "Ortsnetz Spannung L3", "mdi:sine-wave"),
    ("frequency", 3, "Ortsnetz Netzfrequenz", "mdi:current-ac"),
    ("grid_power", 4, "Ortsnetz Netzleistung", "mdi:transmission-tower"),
    ("battery_soc", 5, "Ortsnetz Akku-Ladestand", "mdi:battery"),
]

CONF_LOCATION = "location"
CONF_SMARTMETER_MODEL = "smartmeter_model"
CONF_ENABLE = "enable"
CONF_TEST_MODE = "test_mode"
CONF_STATISTICS = "statistics"
CONF_SEND_NOW = "send_now"
CONF_LOCATION_TEXT = "location_text"
CONF_MODEL_TEXT = "model_text"
CONF_STATUS = "status"
CONF_CONFIGURATION = "configuration"
CONF_LAST_PAYLOAD = "last_payload"
CONF_TRAFFIC_LIGHT = "traffic_light"
CONF_STORAGE_RECOMMENDATION = "storage_recommendation"
CONF_LOCATION_PRECISION = "location_precision"
CONF_PRECISION_SELECT = "precision_select"

# Standort-Genauigkeit: Nachkommastellen 3..6 (bei ca. 52° Breite)
GENAU_OPTIONEN = [
    "3 Stellen (ca. 100 m)",
    "4 Stellen (ca. 10 m)",
    "5 Stellen (ca. 1 m)",
    "6 Stellen (ca. 0,1 m)",
]


def _sel(feld):
    return f"{feld}_select"


def _standort(value):
    """'52.425219, 11.203260' (wie aus OpenStreetMap/Google kopiert) prüfen."""
    value = cv.string_strict(value)
    teile = value.replace(";", " ").replace(",", " ").split()
    if len(teile) != 2:
        raise cv.Invalid("Standort als 'Breite, Länge' angeben, z. B. '52.425219, 11.203260'")
    try:
        lat, lon = float(teile[0]), float(teile[1])
    except ValueError as e:
        raise cv.Invalid("Standort: Zahlen mit Punkt angeben, z. B. '52.425219, 11.203260'") from e
    if not (-90 <= lat <= 90 and -180 <= lon <= 180) or (lat == 0 and lon == 0):
        raise cv.Invalid("Standort außerhalb des gültigen Bereichs")
    return f"{lat:.6f}, {lon:.6f}"


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Ortsnetz),
            cv.GenerateID(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
            # Startwerte (in der Weboberfläche änderbar)
            cv.Optional(CONF_LOCATION): _standort,
            cv.Optional(CONF_SMARTMETER_MODEL): cv.All(cv.string_strict, cv.Length(max=120)),
            # Nachkommastellen des gesendeten Standorts (öffentliche Karte!): 3 ≈ 100 m … 6 ≈ 0,1 m
            cv.Optional(CONF_LOCATION_PRECISION, default=3): cv.int_range(min=3, max=6),
            **{cv.Optional(f[0]): cv.use_id(sensor.Sensor) for f in FELDER},
            # mindestens 5 min (Vorgabe des Projekts), nur Vielfache von 5 min
            cv.Optional(CONF_INTERVAL, default="300s"): cv.All(
                cv.positive_time_period_seconds,
                cv.Range(min=cv.TimePeriod(seconds=300), max=cv.TimePeriod(seconds=3600)),
            ),
            # Einträge in Weboberfläche / Home Assistant (Name/Symbol/internal änderbar)
            cv.Optional(CONF_ENABLE, default={CONF_NAME: "Ortsnetz senden"}): switch.switch_schema(
                OnaSwitch, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:upload-network",
                default_restore_mode="RESTORE_DEFAULT_OFF"),
            cv.Optional(CONF_TEST_MODE, default={CONF_NAME: "Ortsnetz Testmodus"}): switch.switch_schema(
                OnaSwitch, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:test-tube",
                default_restore_mode="RESTORE_DEFAULT_OFF"),
            cv.Optional(CONF_STATISTICS, default={CONF_NAME: "Ortsnetz Statistik senden"}): switch.switch_schema(
                OnaSwitch, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:chart-bell-curve",
                default_restore_mode="RESTORE_DEFAULT_ON"),
            cv.Optional(CONF_SEND_NOW, default={CONF_NAME: "Ortsnetz jetzt senden"}): button.button_schema(
                JetztButton, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:send"),
            cv.Optional(CONF_LOCATION_TEXT, default={CONF_NAME: "Ortsnetz Standort"}): text.text_schema(
                OnaText, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:map-marker", mode="TEXT"),
            cv.Optional(CONF_PRECISION_SELECT, default={CONF_NAME: "Ortsnetz Standort-Genauigkeit"}): select.select_schema(
                GenauSelect, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:crosshairs-gps"),
            cv.Optional(CONF_MODEL_TEXT, default={CONF_NAME: "Ortsnetz Zählermodell"}): text.text_schema(
                OnaText, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:meter-electric", mode="TEXT"),
            **{
                cv.Optional(_sel(f[0]), default={CONF_NAME: f[2]}): select.select_schema(
                    FeldSelect, entity_category=ENTITY_CATEGORY_CONFIG, icon=f[3])
                for f in FELDER
            },
            cv.Optional(CONF_STATUS, default={CONF_NAME: "Ortsnetz Status"}): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC, icon="mdi:cloud-check"),
            cv.Optional(CONF_CONFIGURATION, default={CONF_NAME: "Ortsnetz Konfiguration"}): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC, icon="mdi:cog"),
            cv.Optional(CONF_LAST_PAYLOAD, default={CONF_NAME: "Ortsnetz letzte Übertragung"}): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC, icon="mdi:code-json"),
            cv.Optional(CONF_TRAFFIC_LIGHT, default={CONF_NAME: "Ortsnetz Ampel"}): text_sensor.text_sensor_schema(
                icon="mdi:traffic-light"),
            cv.Optional(CONF_STORAGE_RECOMMENDATION, default={CONF_NAME: "Ortsnetz Speicherempfehlung"}): text_sensor.text_sensor_schema(
                icon="mdi:battery-sync"),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on(["esp32", "host"]),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))
    cg.add(var.set_interval_s(int(config[CONF_INTERVAL].total_seconds)))
    cg.add(var.set_version(f"esphome-{VERSION}"))
    if CONF_LOCATION in config:
        cg.add(var.set_default_location(config[CONF_LOCATION]))
    if CONF_SMARTMETER_MODEL in config:
        cg.add(var.set_default_model(config[CONF_SMARTMETER_MODEL]))

    for key, idx, _, _ in FELDER:
        s = await select.new_select(config[_sel(key)], options=["– keiner –"])
        cg.add(s.set_parent(var))
        cg.add(s.set_feld(idx))
        cg.add(var.set_select(idx, s))
        if key in config:
            cg.add(var.set_default_sensor(idx, await cg.get_variable(config[key])))

    for key, setter in ((CONF_ENABLE, "set_enable"), (CONF_TEST_MODE, "set_test"), (CONF_STATISTICS, "set_stats")):
        sw = await switch.new_switch(config[key])
        cg.add(sw.set_parent(var))
        cg.add(getattr(var, setter)(sw))

    g = await select.new_select(config[CONF_PRECISION_SELECT], options=GENAU_OPTIONEN)
    cg.add(g.set_parent(var))
    cg.add(var.set_genau_select(g))
    cg.add(var.set_default_precision(config[CONF_LOCATION_PRECISION]))

    b = await button.new_button(config[CONF_SEND_NOW])
    cg.add(b.set_parent(var))

    t = await text.new_text(config[CONF_LOCATION_TEXT], max_length=64)
    cg.add(t.set_parent(var))
    cg.add(t.set_art(0))
    cg.add(var.set_location_text(t))
    t = await text.new_text(config[CONF_MODEL_TEXT], max_length=120)
    cg.add(t.set_parent(var))
    cg.add(t.set_art(1))
    cg.add(var.set_model_text(t))

    for key, setter in (
        (CONF_STATUS, "set_status_sensor"),
        (CONF_CONFIGURATION, "set_config_sensor"),
        (CONF_LAST_PAYLOAD, "set_payload_sensor"),
        (CONF_TRAFFIC_LIGHT, "set_ampel_sensor"),
        (CONF_STORAGE_RECOMMENDATION, "set_empfehlung_sensor"),
    ):
        ts = await text_sensor.new_text_sensor(config[key])
        cg.add(getattr(var, setter)(ts))

    if CORE.is_esp32:
        from esphome.components import esp32

        esp32.request_http_client()
        esp32.require_certificate_bundle()

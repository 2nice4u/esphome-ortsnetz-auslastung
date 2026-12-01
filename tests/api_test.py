import asyncio, sys
from aioesphomeapi import APIClient
async def main():
    c = APIClient("127.0.0.1", 6053, None)
    await c.connect(login=True)
    ents, _ = await c.list_entities_services()
    by = {e.name: e for e in ents}
    for e in ents:
        if type(e).__name__ == "SelectInfo": print("SELECT", e.name, list(e.options))
    st = {}
    def cb(s): st[s.key] = s
    c.subscribe_states(cb)
    await asyncio.sleep(3)
    def show():
        for n in ["Ortsnetz Status", "Ortsnetz Konfiguration", "Ortsnetz letzte Übertragung", "Ortsnetz Standort", "Ortsnetz Zählermodell", "Ortsnetz senden", "Ortsnetz Testmodus"]:
            k = by[n].key
            print(f"  {n}: {getattr(st.get(k), 'state', None)}")
    show()
    # Testmodus an, jetzt senden
    c.switch_command(by["Ortsnetz Testmodus"].key, True)
    await asyncio.sleep(1)
    c.button_command(by["Ortsnetz jetzt senden"].key)
    await asyncio.sleep(1)
    print("-- nach Testmodus + jetzt senden"); show()
    # Auswahl ändern: L3 = Spannung L2, Leistung = Leistung gesamt
    c.select_command(by["Ortsnetz Spannung L3"].key, "Spannung L2")
    c.select_command(by["Ortsnetz Netzleistung"].key, "Leistung gesamt")
    c.text_command(by["Ortsnetz Standort"].key, "52,4795 11,2017")
    await asyncio.sleep(3)
    c.button_command(by["Ortsnetz jetzt senden"].key)
    await asyncio.sleep(1)
    print("-- zweites Mal sofort (Sperre erwartet)"); show()
    c.text_command(by["Ortsnetz Standort"].key, "Quatsch")
    await asyncio.sleep(1)
    print("-- ungültiger Standort"); show()
    await c.disconnect()
asyncio.run(main())

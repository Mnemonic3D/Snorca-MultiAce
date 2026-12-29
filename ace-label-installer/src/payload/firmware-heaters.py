"""Thermal readiness checks for firmware and patch operations."""
import math

HEATERS = ("extruder", "extruder1", "extruder2", "extruder3", "heater_bed")
CHAMBER = "heater_generic dragonbreath"
HEATER_REGISTRY = ":7125/printer/objects/query?heaters"
HEATER_URL = HEATER_REGISTRY + "&" + "&".join(HEATERS)
CHAMBER_URL = HEATER_URL + "&heater_generic%20dragonbreath"


def registered_heaters(status):
    names=status["heaters"]["available_heaters"]
    require(isinstance(names,list) and all(isinstance(n,str) for n in names),"Invalid heater registry")
    active=frozenset(names)
    require(len(active)==len(names) and active in (frozenset(HEATERS),frozenset((*HEATERS,CHAMBER))),"Unrecognized heater configuration")
    return active

def check_thermal(status):
    for name in registered_heaters(status):
        item=status.get(name,{})
        require(all(type(item.get(k)) in (float,int) and math.isfinite(item[k]) for k in ("target","power","temperature")),
                "Missing or invalid heater reading: "+name)
        require(item["target"]==0 and item["power"]==0 and 0<=item["temperature"]<=50,"Wait for cool, inactive heaters: "+name)

def read_thermal():
    registry=registered_heaters(get(HEATER_REGISTRY)["result"]["status"])
    url=CHAMBER_URL if CHAMBER in registry else HEATER_URL
    status=get(url)["result"]["status"]
    require(registered_heaters(status)==registry,"Heater registry changed during readiness check")
    check_thermal(status)

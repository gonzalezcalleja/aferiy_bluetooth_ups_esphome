import voluptuous as vol
import ipaddress
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor, binary_sensor, socket
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32", "network"]
AUTO_LOAD = ["socket", "sensor", "binary_sensor"]
Nut = cg.esphome_ns.namespace("aferiy_nut").class_("Nut", cg.Component)
FIELDS = ("battery_percent", "remaining_time", "charging_power", "output_power",
          "ac_in_voltage", "ac_in_frequency", "ac_out_voltage", "ac_out_frequency")
FLAGS = ("connected", "grid_power", "ac_output")


def address(value):
    try:
        addr = ipaddress.IPv4Address(cv.string_strict(value))
    except ValueError as exc:
        raise cv.Invalid("Se requiere una IPv4 individual") from exc
    if addr.is_multicast or addr.is_unspecified or addr.is_reserved:
        raise cv.Invalid("IPv4 no válida para un cliente")
    return str(addr)


def unique_users(users):
    if len(set(u["username"] for u in users)) != len(users):
        raise cv.Invalid("Usuarios NUT duplicados")
    return users


CLIENT = cv.Schema({
    cv.Required("ip"): address,
    cv.Required("username"): cv.All(cv.string_strict, vol.Match(r"^[A-Za-z0-9_.-]{1,32}$")),
    cv.Required("password"): cv.All(cv.string_strict, vol.Match(r"^[A-Za-z0-9_.-]{20,64}$")),
})
CONFIG_SCHEMA = cv.All(
    cv.Schema({
        cv.GenerateID(): cv.declare_id(Nut),
        cv.Required("clients"): cv.All(cv.ensure_list(CLIENT), cv.Length(min=1, max=8), unique_users),
        cv.Optional("enable_low_battery", default=False): cv.boolean,
        **{cv.Required(k): cv.use_id(sensor.Sensor) for k in FIELDS},
        **{cv.Required(k): cv.use_id(binary_sensor.BinarySensor) for k in FLAGS},
    }).extend(cv.COMPONENT_SCHEMA),
    socket.consume_sockets(8, "aferiy_nut"),
    socket.consume_sockets(1, "aferiy_nut", socket.SocketType.TCP_LISTEN),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    for i, key in enumerate(FIELDS):
        cg.add(var.watch(i, await cg.get_variable(config[key])))
    for i, key in enumerate(FLAGS):
        cg.add(var.flag(i, await cg.get_variable(config[key])))
    for client in config["clients"]:
        cg.add(var.allow(client["ip"], client["username"], client["password"]))
    cg.add(var.low_battery(config["enable_low_battery"]))

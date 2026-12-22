"""Audit the compiled mux selections against Linux's D1/T113 pin driver."""
from pathlib import Path
import re
import subprocess
import sys

dtb, driver = sys.argv[1:]
source = Path(driver).read_text()
pins = re.split(r'SUNXI_PIN\(SUNXI_PINCTRL_PIN\(([A-Z]), (\d+)\),', source)
functions = {
    f"P{port}{num}": set(re.findall(r'SUNXI_FUNCTION\(0x\w+, "(\w+)"', block))
    for port, num, block in zip(pins[1::3], pins[2::3], pins[3::3])
}


def get(node, key, kind="s"):
    return subprocess.check_output(["fdtget", "-t", kind, dtb, node, key], text=True).strip()


def node(symbol):
    return get("/__symbols__", symbol)


expected = {
    "uart3": {"PB6", "PB7"},
    "uart4": {"PB2", "PB3"},
    "mmc0": {f"PF{i}" for i in range(6)},
    "i2c2": {"PE12", "PE13"},
    "i2s1": {f"PG{i}" for i in range(11, 16)},
}
symbols = subprocess.check_output(["fdtget", "-p", dtb, "/__symbols__"], text=True).split()
groups = {}
pio = node("pio")
for label in symbols:
    path = node(label)
    if path.startswith(pio + "/"):
        groups[get(path, "phandle", "u")] = path

claimed = {"PB4", "PF6"}  # status LED and card detect
assert get(node("mmc0"), "cd-gpios", "u").split()[1:] == ["5", "6", "1"]
for peripheral, required in expected.items():
    device = node(peripheral)
    assert get(device, "status") == "okay"
    selected = set()
    for handle in get(device, "pinctrl-0", "u").split():
        group = groups[handle]
        fn = get(group, "function")
        for pin in get(group, "pins").split():
            assert pin not in claimed, (pin, "duplicate pin")
            assert fn in functions[pin], (pin, fn, "unsupported function")
            assert fn.split("_")[0] == peripheral
            claimed.add(pin)
            selected.add(pin)
    assert selected == required, (peripheral, selected, required)
    print(peripheral, *sorted(selected))
assert get(node("uart3"), "current-speed", "u") == "2000000"
assert get(node("uart4"), "current-speed", "u") == "115200"
assert get("/aliases", "serial1") == node("uart3")
assert get("/aliases", "serial0") == node("uart4")
assert get(node("es8388"), "reg", "u") == "16"
assert node("es8388").startswith(node("i2c2") + "/")

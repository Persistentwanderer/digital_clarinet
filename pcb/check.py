"""Offline checks for the pre-layout source and connector contract."""
import csv
from pathlib import Path
from atopile.compiler.parse import parse_file

root = Path(__file__).parent
board = root / "e-clarinet-pcb"
for path in sorted(board.glob("*.ato")):
    parse_file(path)
    print("Parsed", path.name)

with (root / "bom_option_b_t113s3.csv").open() as f:
    parts = {ref: code for _, refs, _, code in list(csv.reader(f))[1:] for ref in refs.split(",")}
fetch = (board / "fetch_parts.sh").read_text()
for ref, code in {"J4": "C160404", "J11": "C160404", "J5": "C160406", "J6": "C160405",
                  "J7": "C160405", "J8": "C160406", "J9": "C160405", "J10": "C160405"}.items():
    assert parts[ref] == code and code in fetch

for file, links in {
    "sensor_frontend": ["j_opt_lh.p7 ~ power_ana.lv", "j_throat.p7 ~ power_ana.lv"],
    "audio_es8388": ["codec.HPVDD ~ avdd_filt", "codec.HPGND ~ power_ana.lv",
                     "codec.DACVREF ~> c_dacvref", "c_dacvref.capacitance = 10uF"],
    "t113_core": ["c_rst.capacitance = 10uF", "j_dbg.p2 ~ dbg_tx", "j_dbg.p3 ~ dbg_rx"],
    "main": ["tp_fel_dp.contact ~ dsp.usb0_dp", "tp_fel_dm.contact ~ dsp.usb0_dm"],
    "power": ["c_seq15.capacitance = 1uF", "c_seq09.capacitance = 1uF",
              "buck_1v5.power_in ~ vsys_dsp", "buck_0v9.power_in ~ vsys_dsp",
              "buck_3v3.power_in ~ vsys\n", "q_dsp.D ~ vsys_dsp.hv"],
}.items():
    source = (board / (file + ".ato")).read_text()
    for link in links:
        assert link in source, link
print("Board source and BOM contract passed")

for file, strips in {
    "optical_strip": {"OpticalStrip4Ch": 7, "OpticalStrip3Ch": 6},
    "hall_4key_strip": {"Hall4KeyStrip": 6, "MouthpieceCarrier": 4},
}.items():
    path = root / "carriers" / (file + ".ato")
    parse_file(path)
    for module, count in strips.items():
        body = path.read_text().split(f"module {module}:")[1].split("\nmodule ")[0]
        assert f"connector = new JST_SM0{count}B_SRSS_TB_LF_SN_package" in body
        assert "connector.p1 ~ power_ana.hv" in body
        assert f"connector.p{count} ~ power_ana.lv" in body
        if module.startswith("Optical"):
            assert f"connector.p{count - 1} ~ ir_sink" in body
        for pin in range(1, count + 1):
            assert body.count(f"connector.p{pin} ~ ") == 1
        print(f"{module} parsed, {count} connector pins mapped")

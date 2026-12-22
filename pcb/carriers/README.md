# Two-layer carrier templates

Use the front copper layer for the sensor pads, 0603 passives and short signal runs. Reserve the back for a ground plane. The JST-SH modules import the main board's generated parts. Run `.venv/pcb/bin/python pcb/check.py` from the repository root for offline syntax and connector checks.

| Template | Main board | Connector | Pin order |
|---|---|---|---|
| MouthpieceCarrier | J4 | C160404 | 3V3, pressure, SS49E bite, ground |
| OpticalStrip4Ch | J5 | C160406 | 3V3, thumb, L1, L2, L3, IR sink, ground |
| OpticalStrip3Ch | J6 | C160405 | 3V3, R1, R2, R3, IR sink, ground |
| Hall4KeyStrip | J7, J9, J10 | C160405 | 3V3, keys 1 through 4, ground |

Each optical cell uses a 10 kΩ pull-up and a 150 Ω LED resistor. The same 0603 footprint accepts the 100 Ω jig variant. The sensor components define numbered electrical pins. Assign and verify the QRE1113GR SMD and SS49E TO-92 land patterns against the parts in hand before layout. These are unrouted templates.

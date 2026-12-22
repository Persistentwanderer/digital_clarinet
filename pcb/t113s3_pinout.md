# Allwinner T113-S3 Pin-by-Pin Netlist & Verification Guide

Before laying down traces, this pin-by-pin verification resolves **two critical schematic fixes** from the high-level architecture:

1. **I2S / UART3 Pinmux Collision Resolved:** On the Allwinner T113-S3, `I2S2` uses `PB7` (MCLK) and `PB6` (LRCK)—which directly collides with `UART3` (`PB6` TX3 / `PB7` RX3). This netlist moves the `ES8388` audio codec to **`I2S1` on Port G (`PG11`–`PG15`)**, keeping `PB6`/`PB7` completely free for the 2 Mbps ESP32-S3 COBS link and assigning **`UART4` (`PB2`/`PB3`)** as the Linux debug console (since `UART0` shares pins with the microSD card).
2. **Internal 1.8 V LDO (`LDOA-OUT`) & Mandatory `DZQ` Pin:** The T113-S3 generates its own 1.8 V rail on **Pin 28 (`LDOA-OUT`)** to feed `VCC-PLL`, `VCC-RTC`, `VDD18-DRAM`, `VCC-LVDS`, and the **1.8 V `RESET` pull-up**—no external 1.8 V regulator is required. Its internal 128 MB DDR3 also requires a **240 Ω ±1% resistor** from **Pin 47 (`DZQ`)** to `GND`.

---

## 1. Power Rails, Internal LDOs & Decoupling Network

Place every `100 nF` (`0603` or `0402`) decoupling capacitor within **2–3 mm** of its assigned pin, with a short via directly to Layer 2 (`GND`).

| Pin # | T113-S3 Signal | Net Connection | Local Decoupling / Circuit | Notes |
| --- | --- | --- | --- | --- |
| **29** | `LDO-IN` | `+3V3_DIG` | `2.2 µF` + `100 nF` to `GND` | Powers internal `LDOA` (1.8 V) and `LDOB` |
| **28** | `LDOA-OUT` | `+1V8_LDOA` | `2.2 µF` X5R to `GND` (mandatory) | Internal 1.8 V (260 mA) rail; feeds PLL, RTC, LVDS, DRAM1.8 |
| **30** | `LDOB-OUT` | `NC` *(or DNP 0 Ω to `+1V5_DDR`)* | Leave open *(or `2.2 µF` if jumper fitted)* | External buck `U9` feeds `+1V5_DDR` to keep SiP thermals low |
| **20** | `VCC-PLL` | `+1V8_LDOA` | `100 nF` to `GND` | Core PLL analog power; keep away from buck inductors |
| **26** | `VCC-RTC` | `+1V8_LDOA` | `100 nF` to `GND` | RTC & `RESET` logic power domain |
| **65** | `VCC-LVDS` | `+1V8_LDOA` | `100 nF` to `GND` | Must remain powered even when LVDS display is unused |
| **Check C5197687** | `VDD18-DRAM` | `+1V8_LDOA` | `100 nF` to `GND` | 1.8 V PHY supply for internal DDR3 (bottom edge near Pin 48) |
| **49, 50** | `VCC-DRAM0`, `VCC-DRAM1` | `+1V5_DDR` (from `U9`) | `10 µF` + 2× `100 nF` to `GND` | Internal 128 MB DDR3 main rail (1.50 V ±5%) |
| **81** | `VDD-SYS2` | `+0V9_CORE` (from `U10`) | `100 nF` to `GND` | Digital system core rail (0.90 V) |
| **Check C5197687** | `VDD-SYS0`, `VDD-SYS1` | `+0V9_CORE` (from `U10`) | `10 µF` + 2× `100 nF` to `GND` | Bottom edge beside `VCC-DRAM`; wide pour to Layer 3 |
| **Check C5197687** | `VDD-CPU0`, `VDD-CPU1` | `+0V9_CORE` (from `U10`) | `10 µF` + 2× `100 nF` to `GND` | Dual Cortex-A7 core rail (top edge); share `U10` 2 A buck |
| **83** | `VCC-IO` | `+3V3_DIG` (from `U8`) | `100 nF` to `GND` | Main 3.3 V GPIO bank (Ports B, C, F) |
| **66** | `VCC-PD` | `+3V3_DIG` | `100 nF` to `GND` | Port D I/O rail |
| **Check C5197687** | `VCC-PE` | `+3V3_DIG` | `100 nF` to `GND` | Port E rail; sets `PE12/PE13` (`TWI2`) to 3.3 V for `ES8388` |
| **Check C5197687** | `VCC-PG` | `+3V3_DIG` | `100 nF` to `GND` | Port G rail; sets `PG11–PG15` (`I2S1`) to 3.3 V for `ES8388` |
| **77** | `VCC-TVOUT` | `+3V3_DIG` | `100 nF` to `GND` | Tie to `+3V3_DIG` even though CVBS out is unused |
| **Check C5197687** | `VCC-USB`, `VCC-TVIN` | `+3V3_DIG` | `100 nF` each to `GND` | USB PHY and analog video input power (top edge) |
| **Check C5197687** | `AVCC`, `HPVCC` | `+3V3_DIG` *(or `+3V3_ANA`)* | `100 nF` to `GND` | Internal codec power; tie `VRA1`/`VRA2` via `1 µF` to `GND` if present on symbol |
| **129 (EPAD)** | `GND` | `GND` | **4×4 grid of 0.3 mm vias** to Layer 2 | Primary ground return and thermal sink for the entire SoC |

---

## 2. Clocks, Reset, FEL Boot & DDR3 Calibration

Keep both crystals and their load capacitors directly adjacent to Pins 22–25 with a clean `GND` guard ring and zero signal traces routed underneath.

| Pin # | T113-S3 Signal | Net Name | External Circuit & Values | Function |
| --- | --- | --- | --- | --- |
| **23** | `DXIN` (`X24MIN`) | `XTAL24M_IN` | 24.000 MHz crystal (`CL = 12 pF`) + `C18 = 18 pF` (C0G) to `GND` | Main system & PLL clock input |
| **22** | `DXOUT` (`X24MOUT`) | `XTAL24M_OUT` | Other leg of 24.000 MHz crystal + `C19 = 18 pF` (C0G) to `GND` | Main clock output |
| **21** | `REFCLK-OUT` | `NC` | Leave unconnected | Optional 24 MHz buffered clock output |
| **25** | `X32KIN` | `XTAL32K_IN` | 32.768 kHz crystal (`CL = 12.5 pF`) + `22 pF` (C0G) to `GND` | RTC / low-power clock input |
| **24** | `X32KOUT` | `XTAL32K_OUT` | Other leg of 32.768 kHz crystal + `22 pF` (C0G) to `GND` *(+ optional `680 kΩ` across crystal)* | RTC clock output |
| **27** | `RESET` | `T113_RST_N` | **`10 kΩ` pull-up to `+1V8_LDOA`** + `10 µF` to `GND` (~100 ms hold) + `SW_RST` button to `GND` | Active-low hardware reset (1.8 V domain, >64 ms requirement) |
| **Check C5197687** | `FEL` | `T113_FEL_N` | `10 kΩ` pull-up to `+3V3_DIG` + `SW_FEL` button to `GND` | Hold LOW on power-up/reset to force USB FEL flashing mode |
| **47** | `DZQ` | `DDR_ZQ` | **`240 Ω ±1%` resistor to `GND`** (mandatory) | Internal 128 MB DDR3 impedance calibration reference |

---

## 3. microSD Boot & Soundbank Interface (`SMHC0` → `J2 TF-01A`)

The T113-S3 BootROM automatically checks `SMHC0` (`PF0`–`PF5`) first when `FEL` is high. Route all 6 traces between 15–30 mm long and length-matched within ±5 mm.

| Pin # | T113-S3 Signal | Alt Function | Net Name | External Circuit | `J2` (`TF-01A`) Pin |
| --- | --- | --- | --- | --- | --- |
| **7** | `PF0` | `SDC0-D1` | `SD0_D1` | `10 kΩ` pull-up to `+3V3_DIG` | Pin 8 (`DAT1`) |
| **8** | `PF1` | `SDC0-D0` | `SD0_D0` | `10 kΩ` pull-up to `+3V3_DIG` | Pin 7 (`DAT0`) |
| **9** | `PF2` | `SDC0-CLK` | `SD0_CLK` | **`33 Ω` series damping resistor** close to `U1` (no pull-up) | Pin 5 (`CLK`) |
| **10** | `PF3` | `SDC0-CMD` | `SD0_CMD` | `10 kΩ` pull-up to `+3V3_DIG` | Pin 3 (`CMD`) |
| **11** | `PF4` | `SDC0-D3` | `SD0_D3` | `10 kΩ` pull-up to `+3V3_DIG` | Pin 2 (`CD/DAT3`) |
| **12** | `PF5` | `SDC0-D2` | `SD0_D2` | `10 kΩ` pull-up to `+3V3_DIG` | Pin 1 (`DAT2`) |
| **13** | `PF6` | `SDC0-DET` | `SD0_DET_N` | `10 kΩ` pull-up to `+3V3_DIG` | Pin 9 (`CD` switch; Pin 10/shield to `GND`) |

*(Power `J2` Pin 4 `VDD` from `+3V3_DIG` with `10 µF` + `100 nF` right at the slot.)*

---

## 4. Audio Codec Interface (`I2S1` + `TWI2` → `U6 ES8388`)

Place `33 Ω` series resistors on all `I2S1` clock/data lines close to `U1` to eliminate high-frequency digital ringing from coupling into the headphone amplifier.

| Pin # | T113-S3 Signal | Alt Function | Net Name | Series / Pull-Up | `U6` (`ES8388`) Pin |
| --- | --- | --- | --- | --- | --- |
| **6** | `PG11` | `I2S1-MCLK` | `AUD_MCLK` | `33 Ω` series resistor | `MCLK` (Pin 1) |
| **Check C5197687** | `PG12` | `I2S1-LRCK` | `AUD_LRCK` | `33 Ω` series resistor | `LRCK` (Pin 7) |
| **Check C5197687** | `PG13` | `I2S1-BCLK` | `AUD_BCLK` | `33 Ω` series resistor | `SCLK` (Pin 4) |
| **Check C5197687** | `PG14` | `I2S1-DIN0` | `AUD_DIN` | `33 Ω` series resistor | `ASDOUT` (Pin 6 — optional Line-In ADC) |
| **Check C5197687** | `PG15` | `I2S1-DOUT0` | `AUD_DOUT` | `33 Ω` series resistor | `DSDIN` (Pin 5 — main DAC playback) |
| **32** | `PE12` | `TWI2-SCK` | `I2C2_SCL` | `4.7 kΩ` pull-up to `+3V3_DIG` | `CCLK` (Pin 27) |
| **31** | `PE13` | `TWI2-SDA` | `I2C2_SDA` | `4.7 kΩ` pull-up to `+3V3_DIG` | `CDATA` (Pin 28) |

*(Tie `ES8388` `CE` Pin 26 to `GND` to lock its I2C address to `0x10` for the mainline Linux `everest,es8388` driver.)*

---

## 5. UART Links & USB FEL Recovery Port

| Pin # | T113-S3 Signal | Alt Function | Net Name | Destination | Purpose |
| --- | --- | --- | --- | --- | --- |
| **80** | `PB6` | `UART3-TX` | `ESP_TO_T113_RX` | `U2` ESP32-S3 `GPIO18` (`RX1`) | T113-S3 status/ack back to ESP32-S3 |
| **79** | `PB7` | `UART3-RX` | `ESP_TO_T113_TX` | `U2` ESP32-S3 `GPIO17` (`TX1`) | **2 Mbps COBS 26-channel sensor stream** |
| **86** | `PB2` | `UART4-TX` | `T113_DBG_TX` | `J11` (`C160404` 4-pin JST-SH Pin 2) | Linux U-Boot / kernel serial console (115200 baud) |
| **85** | `PB3` | `UART4-RX` | `T113_DBG_RX` | `J11` (`C160404` 4-pin JST-SH Pin 3) | Linux serial console input |
| **84** | `PB4` | `GPIO` | `T113_STAT_LED` | Optional `1 kΩ` + SMD LED to `GND` | Heartbeat / audio-ready status LED |
| **82** | `PB5` | `GPIO` | `ESP_SYNC_IRQ` | Optional wire to `U2` ESP32-S3 `GPIO10` | Optional hardware wake/sync trigger |
| **Check C5197687** | `USB0-DP`, `USB0-DM` | `USB0 DRD` | `T113_USB0_DP/DM` | 4-pin test pads (`DP/DM/5V/GND`) | Emergency FEL flashing & USB gadget SSH access |

*(Using `UART4` on `PB2`/`PB3` for the Linux console avoids conflicting with `SMHC0` microSD boot on `PF2`/`PF4`.)*

---

## 6. Unused Pins Termination Rules

| Unused Pin Group | Pin Numbers | Termination |
| --- | --- | --- |
| **SPI0 / eMMC** (`PC2`–`PC7`) | **14–19** | Leave unconnected *(or route to a footprint for optional `W25Q128` SPI NOR boot flash)* |
| **Display / LVDS** (`PD0`–`PD22`) | **67–76** + bottom edge `PD0–9, 20–22` | Leave unconnected (`NC`); set to `io_disabled` in Linux Device Tree |
| **Camera / RMII** (`PE0`–`PE11`) | Bottom edge (`33–44` area) | Leave unconnected (`NC`) |
| **Analog TV / Internal Audio** (`TVOUT0`, `TVIN0/1`, `HPOUTL/R`, `MICIN3`, `LINEIN`) | **78** + top edge | Leave unconnected (`NC`) |
| **USB1 Host** (`USB1-DP`, `USB1-DM`) | Top edge | Leave unconnected (`NC`) |

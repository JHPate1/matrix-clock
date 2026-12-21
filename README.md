# Matrix Clock

My room looked empty and I wanted a way to check the time and weather without picking up my phone.

Built around an ESP32-S3 and a P4 64x32 HUB75 LED matrix, powered by a single USB-C cable (5V 5A). Shows the time, weather icon, indoor temp/humidity (SHT40), outdoor temp/humidity (Open-Meteo), has a speaker and mic, and drives a WS2812B strip behind the panel for wall glow.

## PCB Renders

| Top | Bottom |
| :---: | :---: |
| ![PCB Top](docs/images/matrix-clock-pcb-top.png) | ![PCB Bottom](docs/images/matrix-clock-pcb-bottom.png) |

## Schematic

![Schematic](docs/images/matrix-clock-schematic.svg)

## Files
- `BOM.csv` - Full 2-clock BOM ($107.29 total)
- `hardware/` - KiCad 10 files (`matrix-clock.kicad_pro`, `.kicad_sch`, `.kicad_pcb`), 3D STEP, and `gerbers/matrix-clock-gerbers.zip`
- `firmware/matrix-clock/` - `matrix-clock.ino` and `platformio.ini`
- `docs/images/` - PCB renders, PCB layout SVG, and schematic SVG

## Parts for 2 Clocks
- **DigiKey:** [BOM.csv](BOM.csv) (20 items) - $54.30 subtotal (~$67.31 with shipping and tariff)
- **AliExpress (2x):** [P4 64x32 HUB75 panel](https://www.aliexpress.us/item/3256807252702808.html) - $24.50 ($12.25 each)
- **AliExpress (1x):** [Item 3256807358398795](https://www.aliexpress.us/item/3256807358398795.html) - $3.49
- **PCBWay (1x):** 96 x 68 mm 2-layer board, 5 pcs - $15.00
- **Buffer (1x):** $10.00
- **Total:** **$107.29** (before DigiKey shipping/tariff)

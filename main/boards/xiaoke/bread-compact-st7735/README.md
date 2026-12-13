# S3 N16R8 ST7735 0.96-inch breadboard

Exact identity: `bread-compact-wifi-lcd-st7735-80x160`. Components: ESP32-S3 N16R8,
ST7735 80x160 8-pin SPI IPS screen, ICS43434, MAX98357A. No 4G module/camera.
This is a local hardware variant derived from the pinned breadboard family;
it is not a variant published in the locked upstream matrix.

Screen logical layout is landscape 160x80. SCL/SCK=GPIO21, SDA/MOSI=47,
RES=45, DC=40, CS=41, BLK=42 (active high). Screen VCC=3.3V, GND common.
Microphone SCK=5, WS=4, SD=6, VDD=3.3V, L/R=GND for the selected left slot.
Amplifier BCLK=15, LRC=16, DIN=7; use the breakout's specified supply and common
GND. Speaker connects across the amplifier's + and - terminals.
In the Launcher, click BOOT (GPIO0) to select the next item, double-click to open it, and hold to start or stop voice. Restart the device to return to the Launcher.
Do not use header position numbers in place of GPIO numbers.

The ST7735 custom init sequence uses the ILI9341 component's compatible MIPI
operations, with ST7735-specific power/gamma/COLMOD commands. It does not send
ILI9341 defaults or use the ST7789 default initializer. Core and App share identical controller parameters, command sequence and
orientation; each repository keeps its own formatting style. Native LVGL owns its coordinate offset;
Core owns panel_set_gap, so the address gap is applied exactly once each.

Initial visible-window offset after rotation is (1,26), BGR=true, inverted=true,
SPI20MHz. The vendor photo has no RAM-origin/scan-direction specification.
These values are provisional until the physical red/green/blue and border test;
this note is not a claim of verified pixel alignment or sound quality.
Factory remains the reviewed 1.75MiB tier and the complete Core+128KiB must fit.
Do not rename 240x320 binaries. Display and input depend on the specific panel.

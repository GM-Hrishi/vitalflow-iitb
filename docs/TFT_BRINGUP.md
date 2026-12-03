# TFT bring-up checklist

For the case where the ST7735S 1.8" display does not switch on although the wiring is believed correct. Work from the top: a dark screen with no backlight and a lit white screen point to different faults.

Sketch: `firmware/tft_bringup/tft_bringup.ino`. It needs only the display wired. It does not use the main firmware.

## Pin map

| Display pin | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| LED / BL | 3V3 |
| RST | GPIO6 |
| DC (A0) | GPIO7 |
| CS | GPIO10 |
| MOSI (SDA) | GPIO11 |
| SCLK (SCK) | GPIO12 |

Some modules print `SDA` and `SCL` on the SPI pins. These are still MOSI and SCLK. They are not the I2C bus on GPIO38 and GPIO39.

## Checks with a multimeter, before flashing

- [ ] 3V3 and GND measured **at the module's own pins**, not at the board.
- [ ] LED/BL measured at 3V3 at the module. With no backlight the panel can be working and still look dead.
- [ ] Continuity from each of CS, DC, RST, MOSI and SCLK at the module back to its GPIO in the table above.
- [ ] No two signals swapped, in particular DC and RST, and MOSI and SCLK.
- [ ] GPIO header pins counted on the board's own silkscreen. S3 dev boards differ in pin order.

## Pin conflicts on the N16R8

- [ ] **GPIO35, GPIO36 and GPIO37 are reserved for octal PSRAM on the N16R8 and must not be used.** None of the display pins use them. Check that no jumper landed on them.
- [ ] GPIO6, 7, 10, 11 and 12 are not wired to anything else (HX711 is 40/41, MAX30102 is 38/39, MAX98357A is 20/21/47, buttons are 4/16/9).

## SPI bus

- [ ] Run the sketch before the main firmware, so no other library has claimed the SPI bus. The sketch is the only SPI user.
- [ ] If the sketch works and the main firmware does not, look for another `SPI.begin()` with different pins, or other code driving GPIO6, 7, 10, 11 or 12.

## Run the sketch

Flash with the FQBN in `CLAUDE.md` over the board's COM (UART bridge) port, then open Serial at 115200. It prints the pin map, then repeats `INITR_BLACKTAB`, `INITR_GREENTAB` and `INITR_REDTAB`, three seconds each, filling red, green, blue and white, and names the variant on the screen.

| What you see | What it points to |
|---|---|
| Nothing on Serial | Wrong port or board settings. This says nothing about the display yet. |
| Serial runs, backlight off | Power: VCC, GND or LED/BL at the module. |
| Backlight on, screen stays white or blank in all variants | Signals: CS, DC, RST, MOSI or SCLK, or a damaged module. |
| Colours appear, but with shifted edges or swapped colours on some variants | Display works. Use the variant that looks correct in the main firmware's `tft.initR()`. |
| All colours correct on `INITR_BLACKTAB` | Display and wiring work. Look at the main firmware next. The main firmware already uses this variant. |

Record what you saw here, with the date. Do not treat any row as confirmed until it has been seen on the bench.

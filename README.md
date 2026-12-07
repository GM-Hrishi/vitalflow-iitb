A bedside add-on for ordinary gravity IV drips. A load cell weighs the bag, the unit works out the fluid left and the flow rate, and it alerts the nurse on its own screen and speaker before the bag runs dry. Every alarm is decided on the device, so it keeps working without Wi-Fi; the ward dashboard is optional.

> **Status: research prototype (TRL 4). Not a certified medical device. Do not use it on patients.**

## Open design, certified product
The firmware, dashboard, test data and documentation here are open under the Apache License 2.0, so anyone can check and build on our work. What hospitals will buy is the certified, serviced unit: licensed manufacture, a quality system, safety testing and support. Please don't use the name "VitalFlow" for your own builds.

## Prototype hardware
ESP32-S3-WROOM-1 N16R8 board, HX711 with a 10 kg load cell, 1.8" ST7735S screen, MAX98357A amp and speaker, 3 buttons. MAX30102 heart rate and SpO2 is an add-on and not validated. Every module plugs into female headers, so parts swap without soldering. Pins are defined in `firmware/vitalflow_v4/vitalflow_v4.ino`.

## Measured so far
- Load cell: -246.6 counts/g from a 206 g reference mass (7 Dec 2026), repeatable within 0.1 %; noise about 0.2 g (standard deviation) with a 100 mL bottle. Details in `docs/hardware/DRIPTRACE_FACTS.md`.
- Alarm, flow and sync logic: PC unit tests in `firmware/vitalflow_v4/tests/`.

## Team and credits
Hrishi, Lingaeshvar and Akash, R.M.K. Engineering College, Chennai. Built for the IITB-Honeywell Sustainability Hackathon 2026 Grand Finale (idea SHI2026-0056).
Open-source libraries: Adafruit GFX and ST7735, Rob Tillaart HX711, SparkFun MAX3010x. AI tools used: Claude and Gemini CLI.

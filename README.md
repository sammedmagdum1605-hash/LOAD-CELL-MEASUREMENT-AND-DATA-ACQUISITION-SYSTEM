# ESP32 Load Cell Measurement and Data Acquisition System

An ESP32-based force measurement and data acquisition system built around an ADS1262 precision 32-bit ADC and a strain-gauge load cell. The project firmware supports calibration, tare storage, filtering, microSD logging, and live TCP streaming to a dashboard.

## System overview

- **Controller:** ESP32
- **ADC:** ADS1262, configured for gain 32 in this firmware
- **Sensor:** Strain-gauge load cell (firmware defaults: 2,000 kg rated capacity, 2.0 mV/V sensitivity)
- **Excitation:** 5 V (verify against the actual load-cell and board wiring)
- **ADC reference assumption:** 2.5 V in the theoretical calibration calculation
- **Storage:** microSD over a separate SPI bus
- **Connectivity:** Wi-Fi and TCP CSV streaming
- **Dashboard data fields:** `Time_s,Force_N,Weight_g`

## Repository contents

```
.
├── README.md
└── Firmware/
    └── Load_Cell_System.ino
```

## Firmware setup

1. Open `Firmware/Load_Cell_System.ino` in Arduino IDE with the ESP32 board support package installed.
2. Install/use the libraries included with the ESP32 Arduino core: SPI, Preferences, FS, SD and WiFi.
3. Update the Wi-Fi and dashboard network settings near the top of the sketch:
   - `WIFI_SSID`
   - `WIFI_PASS`
   - `SERVER_IP`
   - `SERVER_PORT`
4. Verify every pin assignment against the actual PCB and module wiring before powering the system.
5. Confirm the load-cell rated capacity, sensitivity, excitation voltage and ADC reference assumptions match the hardware.
6. Upload the firmware and use the Serial Monitor at **115200 baud**.

The public source intentionally contains placeholders for Wi-Fi credentials and the dashboard IP. Enter local values on your own machine; do not commit passwords, tokens, or private network details.

## Calibration and operation

The sketch includes serial commands for guided calibration, direction checking, tare, zero checking, calibration reports, SD recording, and network streaming. Send `h` or inspect the command menu printed by the firmware at startup for the current command list. Perform calibration with known, safely applied reference loads and verify readings over the intended operating range.

## Data logging

The SD logger writes CSV records containing serial number, elapsed time, raw ADC counts, net counts, calculated weight and force. A new log file is created for each recording session.

## Important engineering notes

- The theoretical counts-per-kilogram calculation depends on the configured load-cell sensitivity, excitation voltage, ADC reference and PGA gain. The empirical calibration points are the authoritative scale factor for the assembled system.
- Do not assume a breakout board's reference or supply wiring from firmware constants alone. Check the board schematic and measure only at identified test points using appropriate lab procedures.
- Confirm mechanical load paths, mounting, overload protection and the load cell's rated limits before testing.
- This repository is a project reference, not a certified weighing instrument or safety-rated measurement system.

## License

No license has been assigned yet. Unless a license is added, normal copyright restrictions apply and reuse is not automatically granted.

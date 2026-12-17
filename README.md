# Automatic Plant Irrigation System

An automatic plant-watering system based on the Xiaomi Flower Care sensor (model **ZX-2807-675**) and an **ESP32-2432S028R Cheap Yellow Display (CYD)**.

The ESP32 reads the Flower Care sensor over Bluetooth Low Energy (BLE). If the measured soil moisture is at or below the threshold configured by the user, a relay switches on a water pump for the configured duration. The pump draws water from a float-valve reservoir and delivers it to the plant through a perforated hose.

The Flower Care sensor is read once every **10 minutes** to reduce BLE activity and preserve its battery. The latest sensor values remain visible on the display between measurements.

## Demo

The video below shows the irrigation system during a function test.

<video src="assets/Function_test.mp4" controls width="720">
  Your browser does not support the video tag.
</video>

## Features

- Reads temperature, brightness, soil moisture, conductivity and battery level from the Flower Care sensor via BLE.
- Performs a sensor measurement immediately after startup and then every 10 minutes.
- Disconnects from the Flower Care sensor after each measurement to reduce battery consumption.
- Keeps the most recently received sensor values on the display between measurements.
- Starts the water pump when soil moisture is less than or equal to the configured threshold.
- Provides an adjustable pump run time.
- Uses non-blocking relay timing, so the touchscreen interface remains responsive while watering.
- Saves both slider settings in the ESP32's non-volatile storage. The values survive a restart or power loss.

## Hardware

### Main components

- Xiaomi Flower Care sensor, model **ZX-2807-675**
- ESP32-2432S028R (Cheap Yellow Display)
- ESP32 relay module
- 5 V water pump
- Water reservoir with float-operated valve
- 5.5 × 2.1 mm DC barrel jack to 2-pin screw terminal adapter
- USB-A power cable for the pump supply
- Power bank
- Micro-USB-to-USB-A or USB-C-to-USB-A cable for the CYD
- Hose suitable for the water pump, with holes punched along its length
- Silicone sealant for sealing the cable and hose outlet

The water reservoir is based on an 8-litre box with a float-operated valve. The box can be connected to a water tap using an M20 connector.

<p align="center">
  <img src="assets/Flowercare.jpg" alt="Flower Care sensor" width="680">
</p>

### Water reservoir

The reservoir stores the water used by the pump. The float-operated valve controls the water level inside the box.

<p align="center">
  <img src="assets/Float-Operated-Valve.jpg" alt="Float-operated valve reservoir" width="680">
</p>

<p align="center">
  <img src="assets/Inside.jpg" alt="Inside of the reservoir" width="680">
</p>

The reservoir can be connected to a water tap using the M20 connector.

<p align="center">
  <img src="assets/M20_Connector.jpg" alt="M20 connector" width="240">
</p>

The reservoir used in this project is available here:

[OLBA 8-litre float-valve tank](https://www.weidezaun.info/olba-schwimmertopf-8-liter.html)

## Wiring and cabling

The water outlet is located at the bottom of the reservoir. Feed the pump hose and the two pump power wires through this outlet. Seal the opening carefully with silicone to prevent water from leaking.

### Pump power

- Connect the pump's black **GND/negative** wire to the negative terminal of the 5.5 × 2.1 mm DC barrel jack screw-terminal adapter.
- Route the pump's red **VCC/positive** wire through the relay's switching contacts.
- Connect the positive supply from the DC barrel jack adapter to the other relay contact, as shown in the wiring photographs.
- Connect the DC barrel jack adapter to the USB-A power output of the power bank.

The relay therefore switches the positive supply to the pump. Check the terminal labels on your relay module and use the wiring photographs as a reference.

### CYD power and relay control

- Power the Cheap Yellow Display from the same power bank using a USB-A-to-Micro-USB or USB-A-to-USB-C cable.
- Connect the relay module's control side to the CYD's Qwiic connector: **VCC, GND and the relay control signal**.
- The current `irrigation-system.ino` sketch defines the relay control output as **GPIO22** (`RELAY_PIN = 22`).

The power bank can be recharged from a mains USB power supply.

### Circuit diagram

<p align="center">
  <img src="assets/irrigation-system_circuit_diagram.png" alt="Irrigation system circuit diagram" width="900">
</p>

### Wiring photographs

<p align="center">
  <img src="assets/Wiring.jpg" alt="Pump and relay wiring" width="680">
</p>

<p align="center">
  <img src="assets/Wiring2.jpg" alt="Additional wiring view" width="680">
</p>

## User interface

The CYD interface has two tabs: **Main** and **Settings**.

### Main tab

The Main tab displays the latest values received from the Flower Care sensor:

- Sensor name and MAC address
- Battery level
- Temperature
- Brightness
- Soil moisture
- Electrical conductivity
- Age of the last successful measurement

The sensor values remain on screen between BLE measurement cycles. The age indicator is refreshed while the cached values remain unchanged.

<p align="center">
  <img src="assets/Main_GUI.jpg" alt="Main tab" width="620">
</p>

### Settings tab

The Settings tab provides two sliders:

| Setting | Range | Default | Description |
|---|---|---|---|
| Moisture threshold | 0–100 % | 18 % | The pump is activated when the measured soil moisture is at or below this value. |
| Relay duration | 0–60 seconds | 23 seconds | How long the relay keeps the water pump switched on. |

The slider values are stored in the ESP32's non-volatile NVS storage using the `Preferences` library. They are restored automatically when the device starts. Changes are saved shortly after the user stops moving a slider.

<p align="center">
  <img src="assets/Settings_GUI.jpg" alt="Settings tab" width="620">
</p>

## How the irrigation cycle works

1. The ESP32 scans for the Flower Care sensor and connects to it.
2. It reads the sensor's battery level and current measurement data.
3. The latest valid values are cached in the ESP32 and shown on the Main tab.
4. The ESP32 compares the soil moisture value with the configured moisture threshold.
5. If `moisture <= threshold`, the relay switches on the pump.
6. The relay switches the pump off after the configured duration.
7. The ESP32 disconnects from the Flower Care sensor.
8. The cached values remain visible. A new measurement is taken after 10 minutes.

If a measurement or connection attempt fails, the last successfully received sensor values are retained on the display.

The relay timing is handled without a blocking `delay()`, so the LVGL interface and touchscreen remain responsive while the pump is running.

## Assembled system

A custom wooden construction holds the electronics and cabling. The water reservoir is placed on top of this construction.

<p align="center">
  <img src="assets/Assembled_system.jpg" alt="Assembled irrigation system" width="680">
</p>

An enclosure for the Cheap Yellow Display can be downloaded here:

[CYD enclosure on Thingiverse](https://www.thingiverse.com/thing:6310957/files)

> **Important:** The enclosure is not waterproof. Keep the display and electronics protected from water.

## Firmware installation

The repository includes:

- `irrigation-system.bin` — compiled firmware image
- `irrigation-system.ino` — Arduino source sketch

Connect the Cheap Yellow Display to your computer using USB. Flash the binary with Espressif's `esptool`.

Replace the serial port in the commands below with the port assigned to your CYD. Run the command from the directory containing `irrigation-system.bin`, or provide the full path to the file.

### Linux

```bash
python3 ~/.arduino15/packages/esp32/tools/esptool_py/4.5.1/esptool.py \
  --chip esp32 \
  --port /dev/ttyUSB0 \
  --baud 460800 \
  write_flash 0x0 irrigation-system.bin
```

### Windows

```powershell
esptool.exe --chip esp32 --port COM3 --baud 460800 write_flash 0x0 irrigation-system.bin
```

Change `/dev/ttyUSB0` or `COM3` to the serial port used by your device.

## Building from source

The Arduino sketch uses the following libraries and ESP32 framework components:

- ESP32 Arduino core
- LVGL
- TFT_eSPI
- XPT2046_Touchscreen
- ESP32 BLE library (`BLEDevice.h`)
- Preferences (`Preferences.h`, included with the ESP32 Arduino core)

Make sure the TFT_eSPI display and pin configuration is set up for the ESP32-2432S028R before compiling. The source sketch contains the display, touchscreen, BLE, UI, measurement-cycle and relay-control configuration.

## Notes

- The Flower Care sensor is only contacted during the scheduled measurement cycle; it is not kept continuously connected.
- The moisture threshold and relay duration are retained across power cycles.
- The water reservoir, pump, hose and electrical connections should be checked regularly for leaks and secure connections.
- Keep all mains-powered equipment away from water. Use an appropriately rated, isolated USB power supply and power bank.

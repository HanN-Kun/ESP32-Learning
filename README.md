# ESP32-Learning

A hands-on learning log for the **ESP32**, built one small project at a time.

The goal is to get comfortable with the board itself and every peripheral it has, starting from simple GPIO and working up to more advanced features. Wi-Fi and Bluetooth were intentionally left for the end, so the fundamentals came first. All levels are complete, and the final stage ends with **TiltPilot**: a motion controller built from an ESP32 and an MPU6050, plus a 3D flight game that you steer by tilting the board.

## Hardware

- **Board:** ESP32 DevKit V1 (ESP-WROOM-32, 30 pins)
- **Framework:** ESP-IDF, developed in VS Code with the Espressif ESP-IDF extension
- **Language:** C (firmware), JavaScript (game)
- **Parts used so far:** LEDs, 1 kΩ, 4.7 kΩ and 10 kΩ resistors, breadboard, jumper wires, MG90S servo, 1000 µF capacitor, buzzer, potentiometer, LDR, BMP280/BME280, MPU6050 (GY-521), DS18B20, HC-SR501 PIR sensor, multimeter, and the on-board BOOT button

## Roadmap

| Level | Topic | Status |
|---|---|---|
| 1 | GPIO and tasks | Done |
| 2 | Timers and PWM | Done |
| 3 | Analog input/output (ADC, DAC, touch) | Done |
| 4 | Communication (UART, I2C, 1-Wire) | Done |
| 5 | ESP32-specific features (dual core, flash storage, deep sleep, pulse counter) | Done |
| 6 | Combined projects | Done |
| Final | Wi-Fi, Bluetooth and the TiltPilot project | Done |

## Level 1: GPIO and tasks

Folder: [`Level-1_GPIO`](Level-1_GPIO)

| Project | What it does | Concepts |
|---|---|---|
| [`Led_ControllWith_Button`](Level-1_GPIO/Led_ControllWith_Button) | An LED follows the button, then toggles on each press | GPIO input and output, pull-up, debounce |
| [`Led_Control_with_Interrupt`](Level-1_GPIO/Led_Control_with_Interrupt) | The same toggle, but the button wakes the code through an interrupt instead of being polled | Interrupts, FreeRTOS queue, task |
| [`Two_Leds_Two_Tasks`](Level-1_GPIO/Two_Leds_Two_Tasks) | Two LEDs blink at different speeds, each driven by its own task | FreeRTOS tasks, delays |

### Wiring used in Level 1

| Part | ESP32 pin | Notes |
|---|---|---|
| LED 1 | GPIO26 | Through a 1 kΩ resistor to GND |
| LED 2 | GPIO27 | Through a 1 kΩ resistor to GND |
| Button | GPIO0 | The on-board BOOT button, active low |

The BOOT button shares its pin with a boot-mode pin, so avoid holding it while the board powers up or resets. Once the program is running it behaves like any other input.

## Level 2: Timers and PWM

Folder: [`Level-2_Timer_PWM`](Level-2_Timer_PWM)

| Project | What it does | Concepts |
|---|---|---|
| [`Hardware_Timer_Led`](Level-2_Timer_PWM/Hardware_Timer_Led) | A hardware timer toggles an LED every 500 ms | GPTimer, alarm callback, auto-reload |
| [`PWM_Led_Fade`](Level-2_Timer_PWM/PWM_Led_Fade) | An LED smoothly fades in and out | LEDC, 5 kHz PWM, 10-bit duty cycle |
| [`Servo_Sweep`](Level-2_Timer_PWM/Servo_Sweep) | Drives a servo back and forth with 1000–2000 µs pulses | LEDC, 50 Hz PWM, 14-bit resolution, pulse width control |
| [`Buzzer_Melody`](Level-2_Timer_PWM/Buzzer_Melody) | Plays a short melody on a buzzer | LEDC frequency change, note table, struct array |

### Wiring used in Level 2

| Part | ESP32 pin | Notes |
|---|---|---|
| LED | GPIO26 | Through a 1 kΩ resistor to GND (timer and fade projects) |
| Servo signal (orange) | GPIO13 | PWM output |
| Servo power (red) | VIN | 5 V from USB; only for a single unloaded servo |
| Servo ground (brown) | GND | |
| 1000 µF capacitor | VIN and GND | Across the servo supply; mind the polarity |
| Buzzer | GPIO25 | Through a 1 kΩ resistor, other leg to GND |

For a loaded servo, use an external 5 V supply and connect its ground to the ESP32 ground.

## Level 3: Analog input and output

Folder: [`Level-3_Analog`](Level-3_Analog)

| Project | What it does | Concepts |
|---|---|---|
| [`ADC_Potentiometer`](Level-3_Analog/ADC_Potentiometer) | Reads a potentiometer and prints raw and millivolt values | ADC oneshot, 12-bit, calibration |
| [`LDR_Light_Sensor`](Level-3_Analog/LDR_Light_Sensor) | Turns an LED on when it gets dark | Voltage divider, averaging, hysteresis |
| [`DAC_Waveform`](Level-3_Analog/DAC_Waveform) | Generates triangle and sine waves and reads them back | 8-bit DAC, ADC readback |
| [`Touch_Button`](Level-3_Analog/Touch_Button) | Touching a wire toggles an LED | Capacitive touch sensor, startup reference, threshold, edge detection |

### Wiring used in Level 3

| Project | Connections |
|---|---|
| Potentiometer | Outer legs to 3V3 and GND, middle leg to GPIO34 |
| LDR | 3V3 → LDR → GPIO34 → 10 kΩ → GND; LED on GPIO26 through 1 kΩ |
| DAC readback | Jumper from GPIO25 to GPIO34 |
| Touch button | Jumper on GPIO4 with the other end left free; LED on GPIO26 through 1 kΩ |

### Measurements

ADC reading compared with a multimeter:

| Position | Multimeter | ESP32 (calibrated) | Difference |
|---|---|---|---|
| Minimum | 0 mV | 142 mV | +142 mV |
| Middle | 1553 mV | 1556 mV | +3 mV |
| Maximum | 3100 mV | 3113 mV | +13 mV |

The calibrated reading is close to the multimeter at the middle and top points, but the ADC cannot read down to 0 V.

LDR readings: about 304–342 mV in the dark and about 3029 mV with a light shining on it.

## Level 4: Communication

Folder: [`Level-4_Communication`](Level-4_Communication)

| Project | What it does | Concepts |
|---|---|---|
| [`UART_Commands`](Level-4_Communication/UART_Commands) | Controls an LED with text commands from the computer and runs a loopback test on UART2 | UART driver, 115200 baud, line buffering, command parsing, loopback |
| [`I2C_BME280`](Level-4_Communication/I2C_BME280) | Finds a BMP280/BME280 and prints temperature and pressure | I2C master driver, address probing, chip ID, factory calibration, compensation formulas |
| [`I2C_MPU6050`](Level-4_Communication/I2C_MPU6050) | Prints acceleration and angular rate on all three axes | I2C at 400 kHz, wake-up register, burst read, unit scaling |
| [`DS18B20_Temperature`](Level-4_Communication/DS18B20_Temperature) | Reads temperature from a DS18B20 once the conversion finishes | Bit-banged 1-Wire, open-drain GPIO, microsecond timing, critical sections, CRC-8 |

All drivers for the sensors are written directly on top of ESP-IDF, without external sensor libraries. An SPI project has not been added yet.

### Wiring used in Level 4

| Project | Connections |
|---|---|
| UART commands | LED on GPIO26 through 1 kΩ; jumper from GPIO17 (TX2) to GPIO16 (RX2) for the loopback test |
| BMP280/BME280 | VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22 |
| MPU6050 | VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22 |
| DS18B20 | VDD to 3V3, GND to GND, DQ to GPIO4; 4.7 kΩ pull-up between DQ and 3V3 |

### UART commands

Type a command in the serial monitor and press Enter:

| Command | Action |
|---|---|
| `ac` | Turns the LED on |
| `kapat` | Turns the LED off |
| `durum` | Prints the LED state |
| `test` | Runs the UART2 loopback test |

## Level 5: ESP32-specific features

Folder: [`Level-5_ESP32_Features`](Level-5_ESP32_Features)

| Project | What it does | Concepts |
|---|---|---|
| [`Dual_Core_Queue`](Level-5_ESP32_Features/Dual_Core_Queue) | One core reads a potentiometer, the other prints the value and drives an LED | Task pinning, dual core, FreeRTOS queue, producer and consumer |
| [`NVS_Storage`](Level-5_ESP32_Features/NVS_Storage) | Keeps the boot count and LED state across resets and power cycles | NVS, key-value storage, commit, flash wear |
| [`Deep_Sleep_PIR`](Level-5_ESP32_Features/Deep_Sleep_PIR) | Sleeps until motion is detected or 30 seconds pass, then reports the wake-up reason | Deep sleep, EXT0 and timer wake-up, RTC memory |
| [`Pulse_Counter`](Level-5_ESP32_Features/Pulse_Counter) | Generates a 1 kHz test signal and counts its pulses over one second | PCNT, glitch filter, edge actions, LEDC |

### Wiring used in Level 5

| Project | Connections |
|---|---|
| Dual core queue | Potentiometer outer legs to 3V3 and GND, middle leg to GPIO34; LED on GPIO26 through 1 kΩ |
| NVS storage | LED on GPIO26 through 1 kΩ; on-board BOOT button (GPIO0) |
| Deep sleep | PIR VCC to VIN, GND to GND, OUT to GPIO33; LED on GPIO26 through 1 kΩ |
| Pulse counter | Jumper from GPIO25 to GPIO18 |

## Level 6: Combined projects

Folder: [`Level-6_Combined`](Level-6_Combined)

These projects combine several peripherals from the earlier levels in a single program.

| Project | What it does | Concepts |
|---|---|---|
| [`Motion_Logger`](Level-6_Combined/Motion_Logger) | Sleeps until the PIR sees motion, then reads temperature and pressure, stores the measurement in flash and goes back to sleep | Deep sleep, EXT0 wake-up, BME280 forced mode, NVS blob, ring buffer of the last 5 records |
| [`Multi_Sensor_Station`](Level-6_Combined/Multi_Sensor_Station) | Reads a BME280, an MPU6050 and a DS18B20 in separate tasks and prints one combined line every 2 seconds | Task per sensor, shared I2C bus, queue, error handling, roll and pitch from the accelerometer, core pinning |
| [`Touch_Menu_Settings`](Level-6_Combined/Touch_Menu_Settings) | A settings menu in the serial monitor, navigated with three touch pads; sets LED brightness and blink mode | Multiple touch channels, PWM, NVS, delayed saving to limit flash writes |
| [`Data_Logger_CLI`](Level-6_Combined/Data_Logger_CLI) | A small terminal: type commands to read the sensor, save, list and delete measurements stored in flash | UART command parsing, BME280, NVS ring buffer of 20 records, confirmation for destructive commands |

### Wiring used in Level 6

| Project | Connections |
|---|---|
| Motion logger | BME280 VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22; PIR VCC to VIN, GND to GND, OUT to GPIO33; LED on GPIO26 through 1 kΩ |
| Multi-sensor station | BME280 and MPU6050 in parallel on GPIO21 (SDA) and GPIO22 (SCL), both on 3V3; DS18B20 DQ to GPIO4 with a 4.7 kΩ pull-up to 3V3 |
| Touch menu | Three jumpers with free ends on GPIO4 (select), GPIO32 (plus) and GPIO33 (minus); LED on GPIO26 through 1 kΩ |
| Data logger | BME280 VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22 |

### Data logger commands

Type a command in the serial monitor and press Enter:

| Command | Action |
|---|---|
| `yardim` | Lists the commands |
| `oku` | Reads the sensor and prints the values without saving |
| `kaydet` | Reads the sensor and saves the measurement to flash |
| `listele` | Lists the saved measurements, oldest first |
| `sil` | Asks for confirmation |
| `sil evet` | Deletes all saved measurements |

## Final: Wi-Fi, Bluetooth and TiltPilot

Folder: [`Final_Wireless`](Final_Wireless)

The final stage has three parts: Wi-Fi (A), Bluetooth Low Energy (B), and TiltPilot (C), a motion controller with its own game.

| Step | Project | What it does | Concepts | Status |
|---|---|---|---|---|
| A1 | [`WiFi_Station`](Final_Wireless/WiFi_Station) | Connects to a Wi-Fi network, prints the IP address and signal strength, and reconnects if the link drops | Station mode, `esp_netif`, event loop, event groups, RSSI | Done |
| A2 | [`SNTP_Time`](Final_Wireless/SNTP_Time) | Gets the time from the internet and prints the local time every second | SNTP, time zones, `strftime` | Done |
| A3 | [`Web_Server`](Final_Wireless/Web_Server) | Serves a web page that shows live temperature and pressure and switches an LED | `esp_http_server`, URI handlers, JSON, `fetch`, sensor task | Done |
| A4 | [`MQTT_Sensor`](Final_Wireless/MQTT_Sensor) | Publishes temperature and pressure to a Mosquitto broker and switches an LED on MQTT commands | `espressif/mqtt`, publish/subscribe, topics, component manager | Done |
| B1 | [`BLE_Server`](Final_Wireless/BLE_Server) | Exposes the temperature over BLE so a phone can read it or subscribe to updates | NimBLE, advertising, GATT, Environmental Sensing service, notifications | Done |
| B2 | [`BLE_Keyboard`](Final_Wireless/BLE_Keyboard) | Acts as a Bluetooth keyboard that sends the space key when the BOOT button is pressed | BLE HID, `esp_hid`, report map, pairing and bonding | Done |
| C1 | [`Tilt_Angle`](Final_Wireless/Tilt_Angle) | Measures roll and pitch with an MPU6050 at 100 Hz | Sensor fusion, complementary filter, axis sign correction | Done |
| C2 | [`TiltPilot_Controller`](Final_Wireless/TiltPilot_Controller) | Turns tilt into normalized flight controls and streams them to the computer, with the BOOT button as fire | Dead zone, normalization, UART protocol, recentering command | Done |
| C3 | [`TiltPilot_Game`](Final_Wireless/TiltPilot_Game) | A 3D flight game in the browser that you steer by tilting the ESP32 | Web Serial, Three.js, WebAudio, game loop | Done |

### Wiring used in the Final stage

| Project | Connections |
|---|---|
| Wi-Fi station, SNTP time | No external wiring |
| Web server, MQTT sensor | BME280 VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22; LED on GPIO26 through 1 kΩ |
| BLE server | BME280 VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22 |
| BLE keyboard | No external wiring; on-board BOOT button (GPIO0) |
| Tilt angle, TiltPilot controller | MPU6050 VCC to 3V3, GND to GND, SDA to GPIO21, SCL to GPIO22; on-board BOOT button (GPIO0) is the fire button; USB cable to the computer |

### Web server endpoints

Open the IP address printed in the serial monitor from a device on the same network:

| Endpoint | Action |
|---|---|
| `/` | Web page with live readings and the LED button |
| `/veri` | Temperature, pressure and LED state as JSON |
| `/led?durum=1` | Turns the LED on |
| `/led?durum=0` | Turns the LED off |

The web server uses plain HTTP without authentication and is intended for a trusted local network only.

<img src="Images_ESP32_Learning/Image-1.png" alt="Web server page" width="420">

*The web page served by the ESP32.*

### MQTT topics

| Topic | Direction | Payload |
|---|---|---|
| `esp32/sensor` | ESP32 → broker | Temperature and pressure as JSON, every 5 seconds |
| `esp32/led` | Broker → ESP32 | `ac` turns the LED on, `kapat` turns it off |

The broker was tested on a local network with anonymous access. Do not expose such a broker to the internet.

### Bluetooth screenshots

<img src="Images_ESP32_Learning/Image-2.jpeg" alt="Bluetooth test screenshot 1" width="520">

<img src="Images_ESP32_Learning/Image-3.jpeg" alt="Bluetooth test screenshot 2" width="260">

*Screenshots from the Bluetooth stage (BLE server and BLE keyboard tests).*

## TiltPilot

TiltPilot turns the ESP32 into a motion controller. Tilting the board steers a fighter jet in a 3D game that runs in the browser.

```
MPU6050 → ESP32 (filter, dead zone, 50 Hz) → USB serial → Web Serial → game in Chrome
```

### C1: Tilt_Angle

The MPU6050 gives acceleration and angular rate. The accelerometer is accurate over time but noisy, while the gyroscope is smooth but drifts. A **complementary filter** blends the two (98% gyroscope, 2% accelerometer) at 100 Hz to get stable roll and pitch angles.

The sensor was mounted upside down on the breadboard, so the axes are corrected in software with sign constants (`ISARET_AX`, `ISARET_AY`, `ISARET_AZ`, `ISARET_GX`, `ISARET_GY`, `ISARET_GZ`). If you mount the sensor in a different orientation, these signs have to be recalculated.

### C2: TiltPilot_Controller

The controller reads the same filtered angles and turns them into game inputs:

- Right after power-up it calibrates the gyroscope (about 3 seconds, keep the board still) and takes the current pose as the neutral position.
- A **dead zone of 3°** ignores small movements; a tilt of **30° or more** gives full deflection. The result is normalized to **-1.0 … +1.0** for roll and pitch.
- The on-board **BOOT button** is the fire button.
- It sends data at **50 Hz** over UART0 at **115200 baud**.

Serial protocol:

| Line / byte | Direction | Meaning |
|---|---|---|
| `T,roll,pitch,fire` | ESP32 → computer | Roll and pitch from -1.0 to +1.0, fire is 0 or 1, sent 50 times per second |
| `M,...` | ESP32 → computer | Information message for humans, ignored by the game |
| `z` | computer → ESP32 | Sets the current pose as the new neutral position |

### C3: TiltPilot_Game

A single-file 3D flight game: [`TiltPilot_Game/index.html`](Final_Wireless/TiltPilot_Game/index.html).

Features:

- Connects directly to the ESP32 through the browser's **Web Serial** API, no drivers or extra software
- Menu with a choice between an **F-16** and an **F-35**
- Guns, enemy jets that shoot back, health, collisions, game over and restart, with tuned difficulty
- Sunset sky, sound effects generated with WebAudio, camera shake and a hit marker
- Pressing `z` in the game sends the recenter command to the ESP32

The game uses [Three.js](https://threejs.org/) 0.160.0 (MIT license), loaded from the jsDelivr CDN through an import map, so the first load needs an internet connection.

How to play:

1. Flash `TiltPilot_Controller` to the ESP32 and leave it connected over USB.
2. Close any serial monitor (for example the one in VS Code), because only one program can use the port.
3. Open `index.html` in **Google Chrome** (or Edge). Browsers without Web Serial support, such as Opera GX, cannot connect.
4. Click the connect button in the game and select the ESP32's serial port.
5. Opening the port resets the ESP32, so it recalibrates. **Keep the board still for about 3 seconds**, then start playing.
6. Tilt to steer, press **BOOT** to fire, and press `z` to recenter if the neutral position drifts.

<table>
  <tr>
    <td><img src="Images_ESP32_Learning/Image-4.png" alt="TiltPilot game screenshot 1" width="100%"></td>
    <td><img src="Images_ESP32_Learning/Image-5.png" alt="TiltPilot game screenshot 2" width="100%"></td>
  </tr>
  <tr>
    <td><img src="Images_ESP32_Learning/Image-6.png" alt="TiltPilot game screenshot 3" width="100%"></td>
    <td><img src="Images_ESP32_Learning/Image-7.png" alt="TiltPilot game screenshot 4" width="100%"></td>
  </tr>
  <tr>
    <td colspan="2"><img src="Images_ESP32_Learning/Image-8.png" alt="TiltPilot game screenshot 5" width="100%"></td>
  </tr>
</table>

*Screenshots from the TiltPilot game.*

## How to build and flash a project

1. Install VS Code and the **Espressif IDF** extension, then let it set up ESP-IDF.
2. Open **one project folder** (for example `Level-1_GPIO/Two_Leds_Two_Tasks`) in VS Code, not the parent folder. The extension looks for `CMakeLists.txt` in the folder you open.
3. Set the target to `esp32` and select the board's serial port.
4. For the Wi-Fi and MQTT projects, copy the example credentials file in `main/` to `main/wifi_bilgi.h` and enter your own values (2.4 GHz network name and password, plus the broker address for MQTT). `wifi_bilgi.h` is git-ignored, so credentials are never committed.
5. For the Bluetooth projects, the project needs a `sdkconfig.defaults` file that enables Bluetooth and NimBLE. If you change it, delete `sdkconfig` and run a full clean before building again.
6. Use the build, flash and monitor buttons in the bottom bar. The flame button does all three at once.

## Power notes

Turning on Wi-Fi or Bluetooth makes the ESP32 draw short bursts of current. A poor micro-USB cable can cause brownout resets. If you see them, change the cable or the USB port first and add a 1000 µF capacitor between VIN and GND (mind the polarity). Do not disable the brownout detector.

## Repository layout

```
ESP32-Learning/
├── README.md
├── .gitignore
├── Images_ESP32_Learning/
├── Level-1_GPIO/
│   ├── Led_ControllWith_Button/
│   ├── Led_Control_with_Interrupt/
│   └── Two_Leds_Two_Tasks/
├── Level-2_Timer_PWM/
│   ├── Hardware_Timer_Led/
│   ├── PWM_Led_Fade/
│   ├── Servo_Sweep/
│   └── Buzzer_Melody/
├── Level-3_Analog/
│   ├── ADC_Potentiometer/
│   ├── LDR_Light_Sensor/
│   ├── DAC_Waveform/
│   └── Touch_Button/
├── Level-4_Communication/
│   ├── UART_Commands/
│   ├── I2C_BME280/
│   ├── I2C_MPU6050/
│   └── DS18B20_Temperature/
├── Level-5_ESP32_Features/
│   ├── Dual_Core_Queue/
│   ├── NVS_Storage/
│   ├── Deep_Sleep_PIR/
│   └── Pulse_Counter/
├── Level-6_Combined/
│   ├── Motion_Logger/
│   ├── Multi_Sensor_Station/
│   ├── Touch_Menu_Settings/
│   └── Data_Logger_CLI/
└── Final_Wireless/
    ├── WiFi_Station/
    ├── SNTP_Time/
    ├── Web_Server/
    ├── MQTT_Sensor/
    ├── BLE_Server/
    ├── BLE_Keyboard/
    ├── Tilt_Angle/
    ├── TiltPilot_Controller/
    └── TiltPilot_Game/
```

Build output, local editor settings and generated configuration files are excluded through `.gitignore`.

# ESP32-Learning

A hands-on learning log for the **ESP32**, built one small project at a time.

The goal is to get comfortable with the board itself and every peripheral it has, starting from simple GPIO and working up to more advanced features. Wi-Fi and Bluetooth are intentionally left for the end, so the fundamentals come first and the wireless projects can be done properly later.

## Hardware

- **Board:** ESP32 DevKit V1 (ESP-WROOM-32, 30 pins)
- **Framework:** ESP-IDF, developed in VS Code with the Espressif ESP-IDF extension
- **Language:** C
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
| Final | Wi-Fi and Bluetooth projects | Next |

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

## How to build and flash a project

1. Install VS Code and the **Espressif IDF** extension, then let it set up ESP-IDF.
2. Open **one project folder** (for example `Level-1_GPIO/Two_Leds_Two_Tasks`) in VS Code, not the parent folder. The extension looks for `CMakeLists.txt` in the folder you open.
3. Set the target to `esp32` and select the board's serial port.
4. Use the build, flash and monitor buttons in the bottom bar. The flame button does all three at once.

## Repository layout

```
ESP32-Learning/
├── README.md
├── .gitignore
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
└── Level-6_Combined/
    ├── Motion_Logger/
    ├── Multi_Sensor_Station/
    ├── Touch_Menu_Settings/
    └── Data_Logger_CLI/
```

Build output, local editor settings and generated configuration files are excluded through `.gitignore`.

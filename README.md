# ESP32 Embedded Systems Final Project

This project is an ESP-IDF application that reads a potentiometer with the
ESP32 ADC and uses the reading to control the position of a motor or servo
through a 50 Hz PWM signal. A push button temporarily takes control of the
motor and moves it between two predefined positions.

## What the code does

When the board starts, the program:

- Prints information about the ESP32 chip, flash memory, and available heap.
- Configures GPIO 0 as an active-low push button with an interrupt.
- Reads the potentiometer using the ADC oneshot driver every 30 ms.
- Converts the ADC reading into an approximate voltage in millivolts.
- Converts the potentiometer position into a PWM duty cycle for the motor.
- Blinks an LED connected to GPIO 2 every two seconds.
- Prints the ADC reading, calculated voltage, and PWM value to the serial monitor.

The button interrupt sends an event to a FreeRTOS queue. When the button is
pressed, the button task temporarily suspends the potentiometer-controlled
motor task, moves the motor to one position, waits one second, moves it to the
other position, waits another second, and then resumes normal potentiometer
control.

## FreeRTOS tasks

| Task | Purpose |
| --- | --- |
| `task_led_blink` | Blinks the status LED on GPIO 2. |
| `task_read_pot` | Reads the potentiometer using ADC2 channel 9. |
| `task_motor_position` | Generates the 50 Hz PWM signal and updates motor position. |
| `task_button_movement` | Responds to button presses and performs the fixed movement sequence. |

## Pin assignments

| Function | GPIO |
| --- | ---: |
| Push button | 0 |
| Blink LED | 2 |
| Potentiometer ground | 33 |
| Potentiometer supply | 14 |
| Motor/servo PWM output | 15 |

The exact ADC channel-to-GPIO mapping depends on the ESP32 target and board.
Check the board's pinout before wiring the potentiometer.

## Requirements

- ESP-IDF installed and configured
- A compatible ESP32 development board
- USB cable
- Potentiometer
- LED and current-limiting resistor
- Push button
- Motor or servo compatible with the PWM output

## Build, flash, and monitor

From the project directory, connect the ESP32 and run:

```bash
idf.py set-target esp32
idf.py build
idf.py -p PORT flash monitor
```

Replace `PORT` with the serial port for your board, such as `/dev/cu.usbserial-XXXX`.
To exit the serial monitor, press `Ctrl-]`.

The application logs values similar to:

```text
Hello! ADC2 Channel2 Raw Data: 1234 994 227
```

These values represent the raw ADC reading, estimated voltage in millivolts,
and current PWM duty-cycle value.

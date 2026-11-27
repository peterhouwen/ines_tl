# ines_tl — Traffic Light

Introduction to Embedded Systems: a pedestrian crossing simulated on an ESP32,
with all LEDs and the request button wired through an MCP23017 I/O expander.

## Overview

- Road traffic light, cycling STOP → PREPARE → GO → SLOW.
- Crosswalk light, cycling HALT → WALK → HURRY → HALT.
- Pedestrian button: pressing it requests the crossing; the road light
  finishes its current phase and then gives the crosswalk right of way.
- Heartbeat LED, proving the system is alive.

Each of these runs as its own FreeRTOS task.

## Hardware

- Target: ESP32 (ESP-IDF v6.0)
- I/O expander: MCP23017 at I2C address 0x20, 100 kHz

```
ESP32                        MCP23017
---------                    -----------------------
GPIO 21 (SDA) ----------- SDA
GPIO 22 (SCL) ----------- SCL
GPIO 15        <--------- INT  (open-drain, falling edge)

GPA0  -> road green
GPA1  -> road yellow
GPA2  -> road red
GPB0  -> crosswalk green
GPB2  -> crosswalk red
GPB3  <- pedestrian button (input, pull-up, interrupt on change)
```

## Software architecture

| Task              | File                  | Role                                            |
|-------------------|-----------------------|-------------------------------------------------|
| Heartbeat         | `managed_components/heartbeat` | Blinks a heartbeat LED                  |
| Controller        | `main/src/controller.c`        | Runs the light sequence, hands over right of way |
| Traffic light     | `main/src/traffic_light1.c`    | Renders the road state to GPA            |
| Traffic light 2   | `main/src/traffic_light2.c`    | Renders the crosswalk state to GPB       |
| Button            | `main/src/button.c`            | Interrupt on the expander INT pin, re-armable |

Task coordination uses FreeRTOS task notifications:

```
Button press -> MCP23017 INT -> ESP32 GPIO15 ISR
    -> notifies controller -> road SLOW -> road STOP
    -> crosswalk WALK -> HURRY -> HALT
    -> notifies button (re-armed)
```

### State machine timings

| Road state | Duration | Lights        |
|------------|----------|---------------|
| STOP       | until crossing done | red |
| PREPARE    | 1 s      | red + yellow  |
| GO         | 5 s      | green         |
| SLOW       | 2 s      | yellow        |

| Crosswalk state | Duration | Lights          |
|-----------------|----------|-----------------|
| HALT            | until button pressed | red |
| WALK            | 3 s      | green           |
| HURRY           | 2 s      | green blinking (250 ms) |

### I/O layer

`main/src/io_hal.c` defines a small HAL (function pointer table) that
decouples the light and button tasks from the expander driver. The HAL keeps
a shadow copy of every register it writes, so the polling tasks only
generate I2C traffic when a light actually changes. Reads bypass the cache.

## Build and flash

The `heartbeat` component is fetched automatically from
[peterhouwen/esp-idf_components](https://github.com/peterhouwen/esp-idf_components)
by the IDF component manager on the first build.

```
idf.py set-target esp32
idf.py build
idf.py -p PORT flash monitor
```

The pedestrian button GPIO defaults to 15 and can be changed with
`CONFIG_GPIO_INPUT_0` (menuconfig: *GPIO configuration*).

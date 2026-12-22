# Two BMC64 Atari joysticks on Pi 4 and Pi 400

This build enables two passive single-fire Atari-compatible DB9 joysticks on BCM2711. It configures all ten GPIOs even if no joystick is plugged in. Check your wiring and existing GPIO assignments **before booting**.

## Wiring (BMC64 GPIO Config 1)

Power off before connecting. The switches connect the signal to common ground (DB9 pin 8). The inputs have internal pull-ups. Use 3.3 V GPIO only. Leave the DB9 supply disconnected. Do not use a controller that drives the pins with 5 V.

| Signal | DB9 | Stick 1 BCM | Header | Stick 2 BCM | Header |
|---|---:|---:|---:|---:|---:|
| Up | 1 | 17 | 11 | 5 | 29 |
| Down | 2 | 18 | 12 | 6 | 31 |
| Left | 3 | 27 | 13 | 12 | 32 |
| Right | 4 | 22 | 15 | 13 | 33 |
| Fire | 6 | 23 | 16 | 19 | 35 |

## Check case LEDs first

Leave LED assignments out of `amiga/dat/bm-amiga.ini` unless needed. Never assign an LED or other output to any joystick GPIO above. In particular **do not enable led_power=23** from older examples. It would turn Fire into an output that the switch can short to ground. There is no automatic conflict check.

For [case LEDs](LEDS.md) the following BCM numbers avoid both sticks if free on your hardware.

```ini
led_power=10
led_disk=9
led_wlan=11
```

## Controls

Stick 1 controls Amiga port 2. Port 1 starts with the USB mouse. A direction or Fire on stick 2 takes over. Release stick 2 completely, then move the mouse or press a mouse button to return. No menu change is needed. Small pointer movements during joystick input are possible because both devices share counters.

This build reserves both gamepad routes for GPIO. Bluetooth pairing can still succeed, but Bluetooth gamepad input and keyboard joystick emulation are suppressed. Ordinary USB keyboard input and F11 navigation remain available.

The v1.56 integration was tested on a Raspberry Pi 400. The Raspberry Pi 4 uses the same BCM2711 build but has not been tested with this adapter.

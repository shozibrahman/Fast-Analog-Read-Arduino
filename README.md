# Fast Analog Read — AVR (ATmega328P)

A direct-register ADC reading library for Arduino Uno/Nano that bypasses
`analogRead()`'s fixed-speed limitation, giving configurable read speed
and resolution for multi-channel analog sensor sampling (potentiometers,
etc).

---

## Table of Contents

- [Why This Exists](#why-this-exists)
- [Hardware Background](#hardware-background)
- [Register Reference](#register-reference)
  - [ADMUX](#admux--adc-multiplexer-selection-register)
  - [ADCSRA](#adcsra--adc-control-and-status-register-a)
  - [ADC / ADCH / ADCL](#adc--adch--adcl--result-registers)
- [Prescaler Reference](#prescaler-reference)
- [Resolution: 8-bit vs 10-bit](#resolution-8-bit-vs-10-bit)
- [Full Code Walkthrough](#full-code-walkthrough)
- [Configuration](#configuration)
- [Performance](#performance)
- [Serial Plotter Usage](#serial-plotter-usage)
- [Limitations](#limitations)

---

## Why This Exists

`analogRead()` always uses a fixed ADC prescaler of 128 (125kHz ADC clock),
giving ~104µs per channel — regardless of what kind of sensor is connected.
This is a safe, conservative default suitable for any sensor, but it's far
slower than necessary for low-impedance sources like potentiometers, which
don't need that much settling time.

This project exposes direct control over the ADC hardware registers,
letting you choose the speed/precision trade-off yourself — up to ~8x
faster reads for suitable sensors.

---

## Hardware Background

The ATmega328P has **one physical ADC circuit**, shared across all analog
pins (A0-A5, or A0-A7 on Nano) through a multiplexer (MUX). Reading
"6 sensors" really means: switch the MUX to pin 0 → convert → switch to
pin 1 → convert → ... one at a time, sequentially. There is no
parallelism at the hardware level — total time always scales linearly
with channel count.

---

## Register Reference

### `ADMUX` — ADC Multiplexer Selection Register

Controls **what** is being measured (reference voltage, result format,
which pin).

| Bits | Name | Function |
|---|---|---|
| 7:6 | REFS1:0 | Voltage reference select. `01` = AVCC (5V) — used in this project |
| 5 | ADLAR | Result adjustment: `0` = right-adjusted (10-bit via `ADC`), `1` = left-adjusted (8-bit via `ADCH` alone) |
| 3:0 | MUX3:0 | Selects active analog pin: `0000`=A0 ... `0101`=A5 |

```cpp
ADMUX = (1 << REFS0);   // REFS0=1, REFS1=0 -> AVCC reference, channel defaults to A0
```

To change only the channel bits without disturbing REFS/ADLAR settings:

```cpp
ADMUX = (ADMUX & 0xF0) | (channel & 0x0F);
```

- `0xF0` = `11110000` — ANDing clears the bottom 4 bits (channel), keeps top 4 untouched
- `channel & 0x0F` — ensures the channel value only occupies the bottom 4 bits
- OR merges them — this is the standard "mask and merge" pattern for editing part of a register

---

### `ADCSRA` — ADC Control and Status Register A

Controls **how fast** and **starts** a conversion.

| Bits | Name | Function |
|---|---|---|
| 7 | ADEN | ADC Enable — must be `1` for the ADC to function |
| 6 | ADSC | ADC Start Conversion — write `1` to begin; hardware auto-clears to `0` when done |
| 2:0 | ADPS2:0 | Prescaler select bits — sets ADC clock = 16MHz / prescaler |

```cpp
ADCSRA = (1 << ADEN) | getPrescalerBits(ADC_PRESCALER); // enable + set speed
ADCSRA |= (1 << ADSC);                                   // start a conversion
while (ADCSRA & (1 << ADSC));                            // wait for ADSC to clear
```

The `while` loop is a **busy-wait**: it repeatedly checks if `ADSC` is
still `1`. The ADC hardware itself flips it back to `0` the instant
conversion finishes — that's the actual signal we're waiting on.

---

### `ADC` / `ADCH` / `ADCL` — Result Registers

| Register | Contents |
|---|---|
| `ADCL` | Low byte of the 10-bit result |
| `ADCH` | High byte of the 10-bit result (or the full 8-bit result if `ADLAR=1`) |
| `ADC` | 16-bit macro that combines `ADCL`+`ADCH` automatically into the full 10-bit value (0-1023) |

In **10-bit mode** (`ADLAR=0`), read via `ADC` — combines both bytes for you.
In **8-bit mode** (`ADLAR=1`), the result is left-shifted so the useful
8 bits land entirely in `ADCH` — meaning you can skip `ADCL` and read
just one register directly.

---

## Prescaler Reference

The prescaler divides the 16MHz system clock down to a valid ADC clock
speed. A single conversion takes **13 ADC clock cycles**.

| Prescaler | ADPS2 | ADPS1 | ADPS0 | ADC Clock | Time/Conversion |
|---|---|---|---|---|---|
| 2 | 0 | 0 | 1 | 8MHz | ~1.6µs |
| 4 | 0 | 1 | 0 | 4MHz | ~3.25µs |
| 8 | 0 | 1 | 1 | 2MHz | ~6.5µs |
| 16 | 1 | 0 | 0 | 1MHz | ~13µs |
| **32** | **1** | **0** | **1** | **500kHz** | **~26µs** |
| 64 | 1 | 1 | 0 | 250kHz | ~52µs |
| 128 (Arduino default) | 1 | 1 | 1 | 125kHz | ~104µs |

The ATmega328P datasheet recommends keeping the ADC clock within
50kHz-200kHz for guaranteed full 10-bit accuracy on arbitrary sources.
Going faster (prescaler 32 or below) trades some of that safety margin
for speed — acceptable for **low-impedance sources** like potentiometers,
where the internal sample-and-hold capacitor charges fully well within
the shorter window anyway.

```cpp
uint8_t getPrescalerBits(uint16_t p) {
  switch (p) {
    case 2:   return 0x01;
    case 4:   return 0x02;
    case 8:   return 0x03;
    case 16:  return 0x04;
    case 32:  return 0x05;
    case 64:  return 0x06;
    case 128: return 0x07;
    default:  return 0x05; // fallback: 32
  }
}
```

This function is just a lookup table — it converts a human-readable
prescaler number (like `32`) into the exact 3-bit pattern (`ADPS2:0`)
the hardware register expects.

---

## Resolution: 8-bit vs 10-bit

**Important:** on the ATmega328P, resolution does **not** change ADC
conversion time. The hardware always performs a full 10-bit conversion
internally — `ADLAR` only changes how that result is *packed* into the
output registers.

| Mode | ADLAR | Range | How to read |
|---|---|---|---|
| 10-bit | 0 | 0-1023 | `ADC` macro (combines `ADCL`+`ADCH`) |
| 8-bit | 1 | 0-255 | `ADCH` alone |

8-bit mode is useful when you want smaller, cleaner values for plotting
or serial bandwidth — not because it's faster.

```cpp
#if ADC_RESOLUTION == 8
  ADMUX |= (1 << ADLAR);
#endif
```

---

## Full Code Walkthrough

```cpp
const uint8_t sensorChannels[] = {0, 1, 2, 3, 4, 5};
const uint8_t NUM_CHANNELS = sizeof(sensorChannels) / sizeof(sensorChannels[0]);
```
`sensorChannels[]` lists which analog pins to read (0=A0, 1=A1, ...).
`NUM_CHANNELS` is auto-calculated as **total array bytes ÷ bytes per
element** — this stays correct even if the array's data type changes
later, unlike hardcoding the count manually.

```cpp
uint16_t sensorValues[NUM_CHANNELS];
```
Storage for the results. `uint16_t` (0-65535) comfortably holds both
8-bit and 10-bit results without overflow.

```cpp
void setupFastADC() {
  ADMUX = (1 << REFS0);
#if ADC_RESOLUTION == 8
  ADMUX |= (1 << ADLAR);
#endif
  ADCSRA = (1 << ADEN) | getPrescalerBits(ADC_PRESCALER);
}
```
Runs once in `setup()`: sets the reference voltage, sets resolution mode,
enables the ADC, and configures the prescaler — establishing the base
configuration that every subsequent read reuses.

```cpp
void readAllSensors() {
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    ADMUX = (ADMUX & 0xF0) | (sensorChannels[i] & 0x0F);
    ADCSRA |= (1 << ADSC);
    while (ADCSRA & (1 << ADSC));
#if ADC_RESOLUTION == 8
    sensorValues[i] = ADCH;
#else
    sensorValues[i] = ADC;
#endif
  }
}
```
Loops through every configured channel: selects the channel, starts a
conversion, waits for it to finish, then stores the result. Since
there's only one physical ADC, these reads are inherently sequential.

```cpp
void loop() {
#if PRINT_TIMING
  unsigned long t0 = micros();
#endif
  readAllSensors();
#if PRINT_TIMING
  unsigned long dt = micros() - t0;
#endif
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    Serial.print(sensorValues[i]);
    if (i < NUM_CHANNELS - 1) Serial.print('\t');
  }
#if PRINT_TIMING
  Serial.print('\t');
  Serial.print(dt);
#endif
  Serial.println();
}
```
Reads all sensors, then prints values tab-separated (`'\t'`) for Serial
Plotter compatibility. `#if PRINT_TIMING` is a **compile-time** switch
(preprocessor directive) — when `PRINT_TIMING` is `0`, the timing code
is deleted entirely before compilation, at zero runtime cost. This
differs from a runtime `if`, which would still compile and check the
condition on every loop.

---

## Configuration

Edit these constants at the top of the file:

```cpp
const uint8_t sensorChannels[] = {0, 1, 2, 3, 4, 5}; // which A-pins to read
#define ADC_PRESCALER   32     // 2,4,8,16,32,64,128 -> lower = faster, noisier
#define ADC_RESOLUTION  10     // 8 or 10
#define BAUD_RATE       115200
#define PRINT_TIMING    1      // 1 = print per-loop read time in µs, 0 = off
```

| Setting | Effect |
|---|---|
| `sensorChannels[]` | Add/remove channels, e.g. `{0,1,2}` for 3 sensors |
| `ADC_PRESCALER` | Sets ADC clock speed — see [Prescaler Reference](#prescaler-reference) |
| `ADC_RESOLUTION` | `10` = 0-1023, `8` = 0-255 |
| `BAUD_RATE` | Serial print speed — see note below |
| `PRINT_TIMING` | Adds a `dt` (microseconds) column for diagnostics |

> **Note on baud rate:** at 6 channels, printing ASCII values over serial
> can take *longer* than the ADC reads themselves. At 115200 baud, a
> full line (~36 bytes) takes several milliseconds — over 100x slower
> than the ~156µs ADC read at prescaler 32. If print speed becomes the
> bottleneck, raise `BAUD_RATE` to 250000 or higher (Serial Monitor and
> Plotter both support it).

---

## Performance

Benchmarks on ATmega328P @ 16MHz, 6 channels, potentiometer sources:

| Prescaler | ADC Clock | Time/Channel | Time/6 Channels | vs stock `analogRead()` |
|---|---|---|---|---|
| 128 (stock) | 125kHz | ~104µs | ~624µs | 1x (baseline) |
| 64 | 250kHz | ~52µs | ~312µs | ~2x faster |
| **32** | **500kHz** | **~26µs** | **~156µs** | **~4x faster** |
| 16 | 1MHz | ~13µs | ~78µs | ~8x faster |

---

## Serial Plotter Usage

Output is tab-separated per line, one column per channel:

```
512	340	891	120	675	443
513	341	889	121	674	442
```

Open **Tools → Serial Plotter**, match `BAUD_RATE`, and each channel
plots as its own trace automatically.

> If `PRINT_TIMING` is enabled, the `dt` column (microseconds) is on a
> completely different scale from the 0-1023 sensor values and will
> visually flatten your other traces. Disable it before plotting; use
> it only for standalone timing checks in Serial Monitor.

---

## Limitations

- AVR-only (ATmega328P family) — not compatible with ESP32, ARM boards
  (Due, Zero, MKR), or other architectures with different ADC peripherals.
- No input validation on channel numbers.
- Prescalers below 32 are only recommended for low-impedance sources
  (potentiometers, voltage dividers) — high-impedance sensors need more
  settling time and may lose accuracy at faster clocks.

## License

MIT

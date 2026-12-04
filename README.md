# JARVIS 8x10 LED Matrix Keychain

Because regular keychains don't boot up like an Arc Reactor, judge your life decisions as a fortune teller, or run Conway's Game of Life on 80 hand-soldered LEDs.

Powered by a humble **Arduino Nano (`ATmega328P`)** and a single capacitive touch sensor, this pocket-sized **8x10 (or 8x8) multiplexed LED matrix keychain** packs 28 everyday animations, a hidden **Conway's Game of Life** simulation, a sarcastic **JARVIS Fortune Teller** with Easter eggs, and a **13-stage bespoke Light Show** — all running non-blocking at ~625 Hz with 7-level PWM brightness and zero ghosting.

![JARVIS 8x10 LED Matrix Keychain](images/matrix1.jpg)

---

## Components Needed

- **Arduino Nano (`ATmega328P`, 5V)** — `1` (the tiny brain doing way too much math for a keychain)
- **Perfboard** — `1`, preferably `5 x 7 cm` (or smaller if you have the guts — and patience — to solder that tight)
- **3mm LEDs (Orange recommended for that Stark HUD glow)** — `80` for `8x10` (or `64` if you prefer `8x8` and slightly less eye strain)
- **330 Ohm Resistors** — `8` (one per row cathode, because burning out an entire row on power-up is not an "animation")
- **TTP223 Capacitive Touch Sensor** — `1` (one button to rule them all)
- **Wire & Solder** — *Lots and lots of it.* Seriously, bring snacks.
- **Power Source** — USB cable or a compact 5V/battery setup for pocket flexing

---

## What It Actually Does

- **Configurable Matrix Size (`8x10` or `8x8`):** Switch between 80 or 64 LEDs with one `#define NUM_COLS` edit.
- **Zero-Ghosting Non-Blocking Multiplexing:**
  - Direct AVR port register manipulation (`rowRegs` / `colRegs`) with explicit blanking between row switches.
  - `200 us` per row (`1600 us` full frame -> **~625 Hz** refresh rate) across 7 PWM phases (**~89 Hz** smooth dimming).
  - Built-in current safety (`MAX_ROW_LEDS 6`) that round-robins bright columns so your Nano's pins live to see tomorrow.
- **28 Crisp Binary Animations:** Hearts, telemetry/voice visualizers, radar, DNA helix, Pong, Pacman, Asteroid Dodge, campfire, raindrops, fireworks, and plenty more to fidget with.
- **Conway's Game of Life (Triple-Tap Secret):**
  - Full `8 x NUM_COLS` toroidal wrap-around grid starting at ~30% random density.
  - 200 ms generation tick with smooth 3-step PWM fade-in / fade-out transitions.
  - Endless-play loop detector remembering the last 8 generation hashes (16-bit), pausing 2 seconds so you can admire a still-life or oscillator before dropping a random reseed or fresh glider.
- **JARVIS Fortune Teller & Easter Eggs:**
  - Pulses a mini Arc Reactor for ~4s, then scrolls `"ASK JARVIS A QUESTION"`.
  - Picks weighted answers (40% positive, 20% neutral + animated `SCANNING`, 40% negative) seeded from floating analog noise on `A7` + `micros()`, never repeating the same reply twice in a row.
  - ~10% chance of chaotic Easter eggs (Creeper boom, Hadouken fireball, `"I AM IRON MAN SIR"`, glitch reboot, and sarcastic protocol warnings).
- **13-Stage Bespoke Light Show (~70s):**
  - Not just a lazy slideshow of the regular modes — 13 custom-coded algorithmic visuals: Spark Ignition, Center-Out Shutter, Dual Laser Crossfire, Strobe Inversion Curtain, Corner Warp Vortex, Mirror Equalizer Beat-Drop, Diamond Iris, Liquid Drip & Splash, High-Voltage Electric Arc, Scanning Barcode, 3-Speed Warp Drive Tunnel, Supernova Detonation, and Curtain Sign-Off.
- **Hardware Sanity Checker Included:** Flash `LEDMatrixTester.ino` first to walk through every single LED 1-by-1 and verify `A6` touch readings over Serial (`115200` baud) before blaming your code for a cold solder joint.

---

## Touch Gesture Controls

Everything runs off a single capacitive touch sensor on pin `A6` (`analogRead(A6) > 512`). While holding, watch the top-left corner pixel (`fb[0][0]`) — it blinks once at **1s** and twice at **3s** so you aren't guessing in the dark.

| Gesture | Normal Mode | Inside Special Mode |
| :--- | :--- | :--- |
| **Single Tap** | Next animation (`1 -> 28 -> 1`) | **Fortune Teller:** Ask question / abort scroll<br>**Light Show / Reel:** Skip to next stage<br>**Game of Life:** Drop glider / reseed |
| **Double Tap** | Sleep / Wake display | Sleep / Wake display |
| **Triple Tap** | Launch **Conway's Game of Life** | Exit Game of Life (back to previous mode) |
| **Hold 1.0s – 2.9s** *(1 blink)* | Launch **JARVIS Fortune Teller** | Exit back to previous mode |
| **Hold 3.0s – 4.9s** *(2 blinks)* | Launch **13-Stage Light Show** | Exit back to previous mode |
| **Hold 5.0s+** | Launch **Secrets Reel** (Easter Egg showcase) | Exit / Switch to Secrets Reel |

---

## Hardware Wiring & Pinout

Built for **Arduino Nano (`ATmega328P`, 5V, 16 MHz)** with a common-row-cathode LED matrix.

### Columns (Anodes, Left -> Right)
*Active column: `OUTPUT HIGH (+5V)` | Inactive columns: `INPUT (High-Z)`*

| Matrix Col | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 *(8x10)* | 9 *(8x10)* |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Arduino Pin** | `D12` | `D11` | `D10` | `D9` | `D8` | `D6` | `D7` | `D5` | `D4` | `D3` |

*(Wait, `D6` before `D7`? Yes. Perfboard routing chooses violence sometimes — change `COL_PINS` at the top of the sketch if your wiring is cleaner.)*

### Rows (Cathodes, Top -> Bottom, via 330 Ohm Resistors)
*Lit pixels: `OUTPUT LOW (GND)` | Unlit pixels: `OUTPUT HIGH (+5V)`*

| Matrix Row | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Arduino Pin** | `D2` | `A4` | `A5` | `A3` | `A2` | `A1` | `A0` | `D13` |
| **AVR Port** | `PD2` | `PC4` | `PC5` | `PC3` | `PC2` | `PC1` | `PC0` | `PB5` |

### Sensors & Entropy
- **Touch Sensor (`TOUCH_PIN`):** `A6` (analog-only pin, active when `> 512`).
- **Entropy Source (`NOISE_PIN`):** `A7` (leave unconnected — free cosmic chaos for `randomSeed()`).

---

## Mode Catalog

### 28 Standard Modes
1. **Beating Heart** — Lub-Dub double heartbeat pulse.
2. **Broken Heart** — Heart splits down the center, separates, and snaps back.
3. **Heart Fill Up** — Hollow heart fills bottom-up, pulses, and drains.
4. **Voice Waveform** — 10 symmetrical speech-burst visualizer bars.
5. **Telemetry ECG** — Scrolling cardiac trace with flatlines and spikes.
6. **Radar Sweep** — Vertical sweep illuminating blinking targets.
7. **Lock-On Reticle** — 4 corner brackets snap onto a 2x2 target diamond.
8. **Particle Orbit** — Solid 2x2 core with two opposing perimeter electrons.
9. **Repulsor Charge** — Diagonal energy streaks converging into a double flash.
10. **Double Helix DNA** — Scrolling interlocking strands with connecting rungs.
11. **Artificial Horizon** — Gyro-style tilting horizon line around center reference.
12. **Perimeter Shield** — Traces edge LEDs clockwise followed by a scan wave.
13. **Binary Data Stream** — Dual 4-column bit blocks separated by a pulsing divider.
14. **Pinwheel Turbine** — 4 rotating turbine blades anchored at the center.
15. **Autonomous Pong** — Self-playing rally where nobody ever loses.
16. **Marching Chevrons** — Nested chevrons sweeping left to right.
17. **Checkerboard Flip** — Alternating odd/even checkerboard strobe.
18. **Chasing Spiral** — 5-pixel segment spiraling inward to the core and back out.
19. **Pacman Chomp** — Animated wedge mouth munching dots across the grid.
20. **Asteroid Dodge** — V-shaped ship weaving around incoming 2x2 asteroids.
21. **Campfire Flame** — Flickering flame simulation with wind sway and embers.
22. **Vertical Raindrops** — Staggered single-pixel rain falling row `0` to `7`.
23. **Puddle Ripples** — Expanding concentric diamond ripples.
24. **Ocean Wave** — Rising diagonal wave crest crashing across the floor.
25. **Newton's Cradle** — 5-ball momentum pendulum simulation.
26. **Breathing Box** — Expanding and contracting hollow square.
27. **Fireworks Burst** — Launching rocket exploding into 8 radial trails.
28. **Waving Flag** — Continuously rippling horizontal wave banner.

### Special & Hidden Modes
- **Power-On Startup:** Arc Reactor ring assembly -> core ramp -> `"JARVIS ONLINE, SIR"`.
- **Conway's Game of Life (`Triple Tap`):** Toroidal cellular automaton with 3-frame PWM fading and automatic stagnation recovery.
- **JARVIS Fortune Teller (`Hold 1s–2.9s`):** Interactive Q&A oracle with 41 categorized responses and 8 Easter eggs.
- **13-Stage Light Show (`Hold 3s–4.9s`):** ~70-second choreographed custom light show ending with `"THAT'S ALL, SIR"`.
- **Secrets Reel (`Hold 5s+`):** Back-to-back showcase of Arc Reactor, Creeper explosion, Hadouken fireball, `"I AM IRON MAN SIR"`, and Beating Heart.

---

## Repository Structure

```text
.
├── LEDMatrixKeychain/
│   └── LEDMatrixKeychain.ino   # Main keychain firmware
├── LEDMatrixTester/
│   └── LEDMatrixTester.ino     # Sequential LED & touch diagnostic test bench
├── images/
│   └── matrix1.jpg             # Keychain hardware photo (add your image here)
├── .gitignore
├── LICENSE
└── README.md
```

---

## Getting Started & Flashing

### Option 1: Arduino IDE
1. Open `LEDMatrixKeychain/LEDMatrixKeychain.ino` in the Arduino IDE.
2. Adjust `#define NUM_COLS 10` at the top if you built an `8x8` matrix instead of `8x10`.
3. Select **Board:** `Arduino Nano` and **Processor:** `ATmega328P` (or `ATmega328P (Old Bootloader)` if you bought the classic cheap clones — no judgment).
4. Pick your COM port and hit **Upload**.

### Option 2: `arduino-cli`
```bash
# Sanity-check your soldering first (recommended before crying over pinouts)
arduino-cli compile --fqbn arduino:avr:nano LEDMatrixTester
arduino-cli upload -p COM4 --fqbn arduino:avr:nano LEDMatrixTester

# Compile & upload the main firmware
arduino-cli compile --fqbn arduino:avr:nano LEDMatrixKeychain
arduino-cli upload -p COM4 --fqbn arduino:avr:nano LEDMatrixKeychain
```

### Compiled Memory Footprint (`arduino:avr:nano`, `NUM_COLS = 10`)
We paid for 32 KB of Flash and we are using practically all of it:
- **`LEDMatrixKeychain.ino`:** `29,498 bytes` Flash (96% of 30,720 bytes) | `1,163 bytes` SRAM (56% of 2,048 bytes)
- **`LEDMatrixTester.ino`:** `3,574 bytes` Flash (11% of 30,720 bytes) | `300 bytes` SRAM (14% of 2,048 bytes)

---

## Customization

All main tuning knobs sit cleanly at the top of `LEDMatrixKeychain/LEDMatrixKeychain.ino`:
- `NUM_COLS`: Set to `10` (`8x10`) or `8` (`8x8`).
- `MAX_ROW_LEDS`: Per-row active LED limit (default `6`).
- `SCROLL_STEP_MS`: Standard text scroll speed in ms per column (default `55`).
- `FORTUNE_SCROLL_MS`: Fortune answer scroll speed (default `45`).

---

## License

Released under the [MIT License](LICENSE). Go build one and burn your fingers responsibly.

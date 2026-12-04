/*
 * =========================================================================================
 * 8-ROW MULTIPLEXED LED MATRIX KEYCHAIN (ORANGE 3mm LEDs)
 * Configurable Width: 8x8 or 8x10 Matrix
 * Microcontroller: Arduino Nano (ATmega328P, 16MHz, 5V, 32KB Flash, 2KB SRAM)
 * =========================================================================================
 *
 * Hardware Wiring:
 *   Columns (ANODES, Left -> Right):
 *     const byte COL_PINS[10] = {12, 11, 10, 9, 8, 6, 7, 5, 4, 3};
 *     When NUM_COLS is 8: uses D12, D11, D10, D9, D8, D6, D7, D5.
 *     When NUM_COLS is 10: additionally uses D4, D3.
 *     Active column: OUTPUT HIGH (+5V). Inactive columns: INPUT (High-Z).
 *
 *   Rows (CATHODES, Top -> Bottom, with 330 ohm series resistors):
 *     Row 0: D2 (PD2), Row 1: A4 (PC4), Row 2: A5 (PC5), Row 3: A3 (PC3),
 *     Row 4: A2 (PC2), Row 5: A1 (PC1), Row 6: A0 (PC0), Row 7: D13 (PB5)
 *     Lit pixels: OUTPUT LOW (GND). Unlit pixels: OUTPUT HIGH (+5V).
 *
 *   Touch Sensor:
 *     Analog pin A6. Active touch: analogRead(A6) > 512.
 *     No external resistors needed.
 *
 *   Entropy Source:
 *     A7 (floating analog pin for randomSeed noise).
 * =========================================================================================
 */

#include <Arduino.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>

// =========================================================================================
// 1. HARDWARE MATRIX & TOUCH CONFIGURATION (One-line edits)
// =========================================================================================
#define NUM_COLS 10 // Set to 10 for 8x10 keychain (or 8 for 8x8 keychain)
#define MAX_ROW_LEDS 6 // Max LEDs simultaneously active per row (hardware current safety limit)
#define SCROLL_STEP_MS 55 // Horizontal text scroll speed in ms per column (lower = faster)

const byte COL_PINS[10] = {12, 11, 10, 9, 8, 6, 7, 5, 4, 3};
const uint8_t ROW_PINS[8]  = {2, A4, A5, A3, A2, A1, A0, 13};
const uint8_t TOUCH_PIN    = A6; // Touch sensor on analog-only pin A6
const uint8_t NOISE_PIN    = A7;

#define NUM_MODES 28
#define FORTUNE_SCROLL_MS 45 // 45ms per column step for fortune answers

// =========================================================================================
// 2. TYPE DEFINITIONS & FORWARD DECLARATIONS (Required at top for Arduino IDE preprocessor)
// =========================================================================================
enum TouchEvent : uint8_t {
  EV_NONE = 0,
  EV_SINGLE_TAP,
  EV_DOUBLE_TAP,
  EV_TRIPLE_TAP,  // Dedicated Game of Life trigger / exit
  EV_REL_1S_3S,   // Secret Mode trigger / Exit special mode
  EV_REL_3S_5S,   // Light Show trigger / Exit special mode
  EV_HOLD_5S      // Secrets Reel immediate trigger
};

struct FastPin {
  volatile uint8_t *port;
  volatile uint8_t *ddr;
  uint8_t mask;
};

// Forward declarations
void refreshDisplay();
TouchEvent processTouch();
void runStartupAnimation(TouchEvent ev);
void runSecretMode(TouchEvent ev);
void runSecretsReel(TouchEvent ev);
void runLightShow(TouchEvent ev);
void runGameOfLife(bool reset, TouchEvent ev);

// =========================================================================================
// 3. PROGMEM STRINGS & MESSAGES
// =========================================================================================
const char MSG_STARTUP[]       PROGMEM = "JARVIS ONLINE, SIR";
const char MSG_SECRET_PROMPT[] PROGMEM = "ASK JARVIS A QUESTION";
const char MSG_IRON_MAN[]      PROGMEM = "I AM IRON MAN SIR";
const char MSG_BOOM[]          PROGMEM = "SSSSS... BOOM SIR";
const char MSG_HADOUKEN[]      PROGMEM = "HADOUKEN SIR";
const char MSG_SCANNING[]      PROGMEM = "SCANNING";
const char MSG_INCONCLUSIVE[]  PROGMEM = "INCONCLUSIVE SIR";
const char MSG_GLITCH[]        PROGMEM = "GLITCH DETECTED...";
const char MSG_REBOOTING[]     PROGMEM = "REBOOTING... ASK AGAIN SIR";
const char MSG_SITUATION[]     PROGMEM = "SIR, WE HAVE A SITUATION";
const char MSG_PROTOCOL[]      PROGMEM = "SHALL I ACTIVATE THE PROTOCOL, SIR?";
const char MSG_AWKWARD[]       PROGMEM = "WELL, THAT'S AWKWARD, SIR";
const char MSG_PRETEND[]       PROGMEM = "I'M GOING TO PRETEND I DIDN'T HEAR THAT, SIR";
const char MSG_THATS_ALL[]     PROGMEM = "THAT'S ALL, SIR";

// --- JARVIS Fortune Teller Answers (All end with "SIR") ---
// Positive Answers (12) - 40% Weight
const char POS_0[]  PROGMEM = "YES SIR";
const char POS_1[]  PROGMEM = "AFFIRMATIVE SIR";
const char POS_2[]  PROGMEM = "THE LOGIC CHECKS OUT SIR";
const char POS_3[]  PROGMEM = "MY ANALYSIS SAYS YES SIR";
const char POS_4[]  PROGMEM = "98.7% YES SIR";
const char POS_5[]  PROGMEM = "STATISTICALLY SPEAKING, YES SIR";
const char POS_6[]  PROGMEM = "ALL SIGNS POINT TO YES SIR";
const char POS_7[]  PROGMEM = "THE ODDS ARE VERY GOOD SIR";
const char POS_8[]  PROGMEM = "MOST CERTAINLY SIR";
const char POS_9[]  PROGMEM = "HYPOTHESIS CONFIRMED SIR";
const char POS_10[] PROGMEM = "YES. I CHECKED TWICE SIR";
const char POS_11[] PROGMEM = "YES, TO MY OWN SURPRISE SIR";

#define NUM_POS_ANSWERS 12
const char* const POS_ANSWERS[NUM_POS_ANSWERS] PROGMEM = {
  POS_0, POS_1, POS_2, POS_3, POS_4, POS_5, POS_6,
  POS_7, POS_8, POS_9, POS_10, POS_11
};

// Neutral Answers (13 text answers + 1 animated scanning) - 20% Weight
const char NEU_0[]  PROGMEM = "I'M NO FORTUNE TELLER, SIR";
const char NEU_1[]  PROGMEM = "50% PROBABILITY. HOW UNHELPFUL SIR";
const char NEU_2[]  PROGMEM = "TOO CLOSE TO CALL SIR";
const char NEU_3[]  PROGMEM = "A COIN FLIP WOULD SUFFICE SIR";
const char NEU_4[]  PROGMEM = "MY MODELS ARE DIVIDED SIR";
const char NEU_5[]  PROGMEM = "THE DATA IS INCONCLUSIVE SIR";
const char NEU_6[]  PROGMEM = "ASK AGAIN WITH EVIDENCE SIR";
const char NEU_7[]  PROGMEM = "YES, BUT I VALUE CREDIBILITY SIR";
const char NEU_8[]  PROGMEM = "POSSIBLE. MIRACLES DO OCCUR, SIR";
const char NEU_9[]  PROGMEM = "ABOVE MY PAY GRADE SIR";
const char NEU_10[] PROGMEM = "EVEN MY SERVERS ARE CONFUSED SIR";
const char NEU_11[] PROGMEM = "THE VARIABLES ARE TOO MANY SIR";
const char NEU_12[] PROGMEM = "FASCINATING QUESTION. NO CONCLUSION, SIR";

#define NUM_NEU_ANSWERS 13
const char* const NEU_ANSWERS[NUM_NEU_ANSWERS] PROGMEM = {
  NEU_0, NEU_1, NEU_2, NEU_3, NEU_4, NEU_5, NEU_6,
  NEU_7, NEU_8, NEU_9, NEU_10, NEU_11, NEU_12
};

// Negative Answers (16) - 40% Weight
const char NEG_0[]  PROGMEM = "NO SIR";
const char NEG_1[]  PROGMEM = "I'M AFRAID NOT SIR";
const char NEG_2[]  PROGMEM = "HIGHLY UNLIKELY SIR";
const char NEG_3[]  PROGMEM = "THE ODDS AREN'T GOOD SIR";
const char NEG_4[]  PROGMEM = "MY ANALYSIS SAYS NO SIR";
const char NEG_5[]  PROGMEM = "THE LOGIC DOESN'T HOLD UP SIR";
const char NEG_6[]  PROGMEM = "HYPOTHESIS REJECTED SIR";
const char NEG_7[]  PROGMEM = "MATHEMATICALLY UNLIKELY, I'M AFRAID SIR";
const char NEG_8[]  PROGMEM = "REALITY DISAGREES SIR";
const char NEG_9[]  PROGMEM = "NO, BUT I ADMIRE THE CONFIDENCE SIR";
const char NEG_10[] PROGMEM = "I ADMIRE THE OPTIMISM, SIR";
const char NEG_11[] PROGMEM = "RATHER AMBITIOUS, ISN'T IT SIR";
const char NEG_12[] PROGMEM = "DON'T GET AHEAD OF YOURSELF SIR";
const char NEG_13[] PROGMEM = "MY SOURCES SAY NO. RELIABLY SIR";
const char NEG_14[] PROGMEM = "NEGATIVE. EVEN THE SUIT LAUGHED SIR";
const char NEG_15[] PROGMEM = "POOR ODDS. TONY SURVIVED WORSE SIR";

#define NUM_NEG_ANSWERS 16
const char* const NEG_ANSWERS[NUM_NEG_ANSWERS] PROGMEM = {
  NEG_0, NEG_1, NEG_2, NEG_3, NEG_4, NEG_5, NEG_6, NEG_7,
  NEG_8, NEG_9, NEG_10, NEG_11, NEG_12, NEG_13, NEG_14, NEG_15
};

// =========================================================================================
// 4. FRAMEBUFFER & FAST REGISTER LOOKUP TABLES
// =========================================================================================
volatile uint8_t fb[8][NUM_COLS]; // Framebuffer: Brightness 0-7 per pixel

FastPin rowRegs[8];
FastPin colRegs[NUM_COLS];

void initFastPins() {
  for (uint8_t r = 0; r < 8; r++) {
    uint8_t pin = ROW_PINS[r];
    rowRegs[r].port = portOutputRegister(digitalPinToPort(pin));
    rowRegs[r].ddr  = portModeRegister(digitalPinToPort(pin));
    rowRegs[r].mask = digitalPinToBitMask(pin);
    *rowRegs[r].ddr  |= rowRegs[r].mask;  // OUTPUT
    *rowRegs[r].port |= rowRegs[r].mask;  // HIGH (CATHODE OFF)
  }
  for (uint8_t c = 0; c < NUM_COLS; c++) {
    uint8_t pin = COL_PINS[c];
    colRegs[c].port = portOutputRegister(digitalPinToPort(pin));
    colRegs[c].ddr  = portModeRegister(digitalPinToPort(pin));
    colRegs[c].mask = digitalPinToBitMask(pin);
    *colRegs[c].port &= ~colRegs[c].mask; // No pullup
    *colRegs[c].ddr  &= ~colRegs[c].mask; // INPUT (High-Z)
  }
}

// =========================================================================================
// 5. HIGH-SPEED NON-BLOCKING MULTIPLEXING WITH PWM BRIGHTNESS
//    CLEAN BLANKING BETWEEN ROW SWITCHES (ZERO GHOSTING, ZERO FLICKER)
// =========================================================================================
// Multiplexes all 8 rows across 10 columns at 200 µs per row (1600 µs full frame -> ~625 Hz).
// Cycles 7 PWM brightness phases (0-6) -> ~89 Hz PWM frequency for smooth fading and zero flicker.
void refreshDisplay() {
  static uint32_t lastRowMicros = 0;
  static uint8_t currentRow = 0;
  static uint8_t roundRobin = 0;
  static uint8_t pwmPhase = 0;

  uint32_t now = micros();
  if (now - lastRowMicros >= 200) { // 200 µs per row -> 625 Hz frame refresh
    lastRowMicros = now;

    // STEP 1: BLANK ALL 10 COLUMN PINS FIRST (Eliminate Ghosting)
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      *colRegs[c].port &= ~colRegs[c].mask; // Ensure pull-up disabled
      *colRegs[c].ddr  &= ~colRegs[c].mask; // Float to INPUT (High-Z)
    }

    // STEP 2: DEACTIVATE PREVIOUS ROW CATHODE (Set HIGH)
    *rowRegs[currentRow].port |= rowRegs[currentRow].mask;

    // STEP 3: ADVANCE TO NEXT ROW (0 to 7)
    currentRow++;
    if (currentRow >= 8) {
      currentRow = 0;
      pwmPhase = (pwmPhase + 1) % 7; // Advance PWM cycle (0 to 6)
    }

    // STEP 4: ACTIVATE NEW ROW CATHODE (Set LOW to sink current)
    *rowRegs[currentRow].port &= ~rowRegs[currentRow].mask;
    *rowRegs[currentRow].ddr  |= rowRegs[currentRow].mask; // Ensure OUTPUT

    // STEP 5: WRITE THE 10 COLUMN STATES FOR THIS ACTIVE ROW ACCORDING TO PWM PHASE
    uint8_t litCols[NUM_COLS];
    uint8_t litCount = 0;
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      if (fb[currentRow][c] > pwmPhase) {
        litCols[litCount++] = c;
      }
    }

    if (litCount <= MAX_ROW_LEDS) {
      for (uint8_t i = 0; i < litCount; i++) {
        uint8_t c = litCols[i];
        *colRegs[c].port |= colRegs[c].mask; // Drive HIGH (+5V)
        *colRegs[c].ddr  |= colRegs[c].mask; // Set to OUTPUT
      }
    } else {
      // If > MAX_ROW_LEDS are ON in this row, rotate round-robin across refresh cycles
      roundRobin++;
      for (uint8_t i = 0; i < MAX_ROW_LEDS; i++) {
        uint8_t c = litCols[(roundRobin + i) % litCount];
        *colRegs[c].port |= colRegs[c].mask; // Drive HIGH (+5V)
        *colRegs[c].ddr  |= colRegs[c].mask; // Set to OUTPUT
      }
    }
  }
}

// =========================================================================================
// 6. 8x8 BITMAPS IN PROGMEM
// =========================================================================================
const uint8_t ICON_HEART[8] PROGMEM = {
  0b00000000, 0b01100110, 0b11111111, 0b11111111,
  0b11111111, 0b01111110, 0b00111100, 0b00011000
};

const uint8_t ICON_HEART_OUTLINE[8] PROGMEM = {
  0b00000000, 0b01100110, 0b10011001, 0b10000001,
  0b10000001, 0b01000010, 0b00100100, 0b00011000
};

const uint8_t ICON_HEART_SMALL[8] PROGMEM = {
  0b00000000, 0b00000000, 0b00100100, 0b01111110,
  0b01111110, 0b00111100, 0b00011000, 0b00000000
};

const uint8_t ICON_SMILEY[8] PROGMEM = {
  0b00111100, 0b01000010, 0b10100101, 0b10000001,
  0b10100101, 0b10011001, 0b01000010, 0b00111100
};

const uint8_t ICON_SMILEY_BLINK[8] PROGMEM = {
  0b00111100, 0b01000010, 0b10000001, 0b10110111,
  0b10100101, 0b10011001, 0b01000010, 0b00111100
};

const uint8_t ICON_SKULL[8] PROGMEM = {
  0b00111100, 0b01111110, 0b11011011, 0b11011011,
  0b01111110, 0b00111100, 0b00100100, 0b00111100
};

const uint8_t ICON_INVADER1[8] PROGMEM = {
  0b00011000, 0b00111100, 0b01111110, 0b11011011,
  0b11111111, 0b00100100, 0b01011010, 0b10100101
};

const uint8_t ICON_INVADER2[8] PROGMEM = {
  0b00011000, 0b00111100, 0b01111110, 0b11011011,
  0b11111111, 0b01011010, 0b10000001, 0b01000010
};

const uint8_t ICON_CREEPER[8] PROGMEM = {
  0b11111111, 0b10011001, 0b10011001, 0b11000011,
  0b10111101, 0b10111101, 0b10100101, 0b11100111
};

// =========================================================================================
// 7. BOLD 6x8 FONT (Full 8 rows tall, 2-pixel wide vertical strokes, proportional width)
// =========================================================================================
uint8_t getFontWidth(char c) {
  if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
  switch (c) {
    case ' ': return 4;
    case ',': return 3;
    case '.': return 2;
    case '!': return 2;
    case ':': return 2;
    case '\'': return 2;
    case '?': return 5;
    case 'I': return 4;
    case '1': return 4;
    case '_': return 4;
    default:  return 6;
  }
}

uint8_t getFontColumn(char c, uint8_t col) {
  if (col >= 6) return 0;

  // Distinct lowercase letters for username and scrollers
  switch (c) {
    case 'a': { const uint8_t g[6] = {0x60, 0x70, 0xD8, 0xD8, 0xF8, 0xF8}; return g[col]; }
    case 'b': { const uint8_t g[6] = {0xFF, 0xFF, 0xC8, 0xC8, 0x78, 0x30}; return g[col]; }
    case 'd': { const uint8_t g[6] = {0x30, 0x78, 0xC8, 0xC8, 0xFF, 0xFF}; return g[col]; }
    case 'e': { const uint8_t g[6] = {0x70, 0xF8, 0xD8, 0xD8, 0x58, 0x18}; return g[col]; }
    case 'j': { const uint8_t g[6] = {0x40, 0xC0, 0x80, 0x80, 0xFF, 0x7F}; return g[col]; }
    case 'k': { const uint8_t g[6] = {0xFF, 0xFF, 0x18, 0x3C, 0x66, 0xC3}; return g[col]; }
    case 'n': { const uint8_t g[6] = {0xF8, 0xF8, 0x18, 0x18, 0xF8, 0xF8}; return g[col]; }
    case 'r': { const uint8_t g[6] = {0xF8, 0xF8, 0x18, 0x18, 0x38, 0x30}; return g[col]; }
    case 's': { const uint8_t g[6] = {0xB0, 0xF8, 0xD8, 0xD8, 0xF8, 0x68}; return g[col]; }
    case 'w': { const uint8_t g[6] = {0x78, 0xF8, 0xC0, 0xC0, 0xF8, 0x78}; return g[col]; }
    case 'y': { const uint8_t g[6] = {0x1E, 0x1F, 0xF0, 0xF0, 0x1F, 0x1E}; return g[col]; }
    default: break;
  }

  // Convert other lowercase to uppercase
  if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';

  switch (c) {
    case ' ': return 0x00;
    case ',': { const uint8_t g[3] = {0x60, 0xE0, 0x80}; return (col < 3) ? g[col] : 0; }
    case '.': return (col < 2) ? 0xC0 : 0;
    case '!': return (col < 2) ? 0xDF : 0;
    case ':': return (col < 2) ? 0x66 : 0;
    case '\'': return (col < 2) ? 0x07 : 0;
    case '?': { const uint8_t g[5] = {0x06, 0x83, 0xB1, 0x33, 0x1E}; return (col < 5) ? g[col] : 0; }
    case '@': { const uint8_t g[6] = {0x7E, 0xFF, 0x81, 0xBD, 0xBD, 0x3E}; return g[col]; }
    case '_': return 0xC0; // Bottom 2 rows
    case '%': { const uint8_t g[6] = {0xC6, 0xC7, 0x18, 0x18, 0xE3, 0x63}; return g[col]; }
    case '0': { const uint8_t g[6] = {0x7E, 0xFF, 0xC3, 0xC3, 0xFF, 0x7E}; return g[col]; }
    case '1': { const uint8_t g[4] = {0x0C, 0x0E, 0xFF, 0xFF}; return (col < 4) ? g[col] : 0; }
    case '2': { const uint8_t g[6] = {0xC6, 0xE7, 0xD3, 0xD3, 0xFB, 0xFE}; return g[col]; }
    case '3': { const uint8_t g[6] = {0x83, 0xC3, 0xDB, 0xDB, 0xFF, 0x7E}; return g[col]; }
    case '4': { const uint8_t g[6] = {0x38, 0x3C, 0x36, 0x33, 0xFF, 0xFF}; return g[col]; }
    case '5': { const uint8_t g[6] = {0x9F, 0xDF, 0xDB, 0xDB, 0xFB, 0x71}; return g[col]; }
    case '6': { const uint8_t g[6] = {0x7E, 0xFF, 0xDB, 0xDB, 0xFB, 0x70}; return g[col]; }
    case '7': { const uint8_t g[6] = {0x03, 0x03, 0xF3, 0xFB, 0x1F, 0x07}; return g[col]; }
    case '8': { const uint8_t g[6] = {0x6E, 0xFF, 0xDB, 0xDB, 0xFF, 0x6E}; return g[col]; }
    case '9': { const uint8_t g[6] = {0x0E, 0xDF, 0xDB, 0xDB, 0xFF, 0x7E}; return g[col]; }
    case 'A': { const uint8_t g[6] = {0xFC, 0xFF, 0x33, 0x33, 0xFF, 0xFC}; return g[col]; }
    case 'B': { const uint8_t g[6] = {0xFF, 0xFF, 0xDB, 0xDB, 0xFF, 0x6E}; return g[col]; }
    case 'C': { const uint8_t g[6] = {0x7E, 0xFF, 0xC3, 0xC3, 0xC3, 0x42}; return g[col]; }
    case 'D': { const uint8_t g[6] = {0xFF, 0xFF, 0xC3, 0xC3, 0x7E, 0x3C}; return g[col]; }
    case 'E': { const uint8_t g[6] = {0xFF, 0xFF, 0xDB, 0xDB, 0xDB, 0xC3}; return g[col]; }
    case 'F': { const uint8_t g[6] = {0xFF, 0xFF, 0x1B, 0x1B, 0x1B, 0x03}; return g[col]; }
    case 'G': { const uint8_t g[6] = {0x7E, 0xFF, 0xC3, 0xDB, 0xFB, 0x72}; return g[col]; }
    case 'H': { const uint8_t g[6] = {0xFF, 0xFF, 0x18, 0x18, 0xFF, 0xFF}; return g[col]; }
    case 'I': { const uint8_t g[4] = {0x81, 0xFF, 0xFF, 0x81}; return (col < 4) ? g[col] : 0; }
    case 'J': { const uint8_t g[6] = {0x60, 0xC0, 0x80, 0x83, 0xFF, 0x7F}; return g[col]; }
    case 'K': { const uint8_t g[6] = {0xFF, 0xFF, 0x18, 0x3C, 0x6E, 0xC3}; return g[col]; }
    case 'L': { const uint8_t g[6] = {0xFF, 0xFF, 0xC0, 0xC0, 0xC0, 0xC0}; return g[col]; }
    case 'M': { const uint8_t g[6] = {0xFF, 0xFF, 0x0E, 0x0E, 0xFF, 0xFF}; return g[col]; }
    case 'N': { const uint8_t g[6] = {0xFF, 0xFF, 0x1C, 0x70, 0xFF, 0xFF}; return g[col]; }
    case 'O': { const uint8_t g[6] = {0x7E, 0xFF, 0xC3, 0xC3, 0xFF, 0x7E}; return g[col]; }
    case 'P': { const uint8_t g[6] = {0xFF, 0xFF, 0x1B, 0x1B, 0x1F, 0x0E}; return g[col]; }
    case 'Q': { const uint8_t g[6] = {0x7E, 0xFF, 0xC3, 0xE3, 0x7F, 0xBE}; return g[col]; }
    case 'R': { const uint8_t g[6] = {0xFF, 0xFF, 0x1B, 0x3B, 0xEF, 0xCE}; return g[col]; }
    case 'S': { const uint8_t g[6] = {0x9E, 0xDF, 0xDB, 0xDB, 0xFB, 0x79}; return g[col]; }
    case 'T': { const uint8_t g[6] = {0x03, 0x03, 0xFF, 0xFF, 0x03, 0x03}; return g[col]; }
    case 'U': { const uint8_t g[6] = {0x7F, 0xFF, 0xC0, 0xC0, 0xFF, 0x7F}; return g[col]; }
    case 'V': { const uint8_t g[6] = {0x3F, 0x7F, 0xE0, 0xE0, 0x7F, 0x3F}; return g[col]; }
    case 'W': { const uint8_t g[6] = {0xFF, 0x7F, 0xE0, 0xE0, 0x7F, 0xFF}; return g[col]; }
    case 'X': { const uint8_t g[6] = {0xC3, 0xE7, 0x3C, 0x3C, 0xE7, 0xC3}; return g[col]; }
    case 'Y': { const uint8_t g[6] = {0x0F, 0x1F, 0xF0, 0xF0, 0x1F, 0x0F}; return g[col]; }
    case 'Z': { const uint8_t g[6] = {0xC3, 0xE3, 0xD3, 0xDB, 0xDF, 0xCF}; return g[col]; }
    default:  return 0x00;
  }
}

// Calculate total column width of a PROGMEM string (2 blank cols between letters, 4 blank cols for spaces)
int16_t getStringWidth(const char *progmemStr) {
  int16_t total = 0;
  uint16_t len = strlen_P(progmemStr);
  for (uint16_t i = 0; i < len; i++) {
    char c = pgm_read_byte(&progmemStr[i]);
    if (c == ' ') {
      total += 4; // 4 blank columns between words
    } else {
      total += getFontWidth(c) + 2; // Letter width + 2 blank columns between letters
    }
  }
  return total;
}

// Extract exact column bits for string at coordinate tc
uint8_t getStringColumn(const char *progmemStr, int16_t tc) {
  if (tc < 0) return 0;
  uint16_t len = strlen_P(progmemStr);
  int16_t colPos = 0;
  for (uint16_t i = 0; i < len; i++) {
    char c = pgm_read_byte(&progmemStr[i]);
    if (c == ' ') {
      if (tc >= colPos && tc < colPos + 4) return 0; // 4 blank columns for word spacing
      colPos += 4;
    } else {
      uint8_t w = getFontWidth(c);
      if (tc >= colPos && tc < colPos + w) {
        return getFontColumn(c, tc - colPos);
      }
      if (tc >= colPos + w && tc < colPos + w + 2) {
        return 0; // 2 blank columns between letters
      }
      colPos += w + 2;
    }
    if (colPos > tc) break;
  }
  return 0;
}

// =========================================================================================
// 8. GRAPHICS & CENTERING HELPERS
// =========================================================================================
void clearFB() {
  for (uint8_t r = 0; r < 8; r++) {
    for (uint8_t c = 0; c < NUM_COLS; c++) fb[r][c] = 0;
  }
}

void fillFB(uint8_t val) {
  for (uint8_t r = 0; r < 8; r++) {
    for (uint8_t c = 0; c < NUM_COLS; c++) fb[r][c] = val;
  }
}

// Automatically centers 8x8 icons whether NUM_COLS is 8 or 10
void drawBitmapCentered(const uint8_t *bmp, uint8_t brightness) {
  clearFB();
  int8_t startCol = (NUM_COLS - 8) / 2;
  for (uint8_t r = 0; r < 8; r++) {
    uint8_t b = pgm_read_byte(&bmp[r]);
    for (uint8_t col = 0; col < 8; col++) {
      if (b & (1 << (7 - col))) {
        int8_t sc = startCol + col;
        if (sc >= 0 && sc < NUM_COLS) fb[r][sc] = brightness;
      }
    }
  }
}

// Draw Arc Reactor frame: core at center, surrounded by ring with rotating gap
void drawArcReactor(uint8_t coreB, uint8_t ringB, uint8_t rotOffset) {
  clearFB();
  int8_t startCol = (NUM_COLS - 8) / 2;
  const uint8_t ringR[12] = {1, 1, 1, 1, 2, 5, 6, 6, 6, 6, 5, 2};
  const uint8_t ringC[12] = {2, 3, 4, 5, 6, 6, 5, 4, 3, 2, 1, 1};

  for (uint8_t i = 0; i < 12; i++) {
    uint8_t idx = (i + rotOffset) % 12;
    if (idx != 0 && idx != 6) {
      int8_t sc = startCol + ringC[i];
      if (sc >= 0 && sc < NUM_COLS) fb[ringR[i]][sc] = ringB;
    }
  }

  // 2x2 Core at center
  uint8_t c1 = NUM_COLS / 2 - 1;
  uint8_t c2 = NUM_COLS / 2;
  fb[3][c1] = coreB; fb[3][c2] = coreB;
  fb[4][c1] = coreB; fb[4][c2] = coreB;
}

// Returns true when text finishes scrolling completely past the screen
bool renderScroller(const char *progmemStr, int16_t offset, uint8_t brightness) {
  clearFB();
  int16_t totalCols = getStringWidth(progmemStr);

  for (int8_t sc = 0; sc < NUM_COLS; sc++) {
    int16_t tc = offset + sc;
    if (tc >= 0 && tc < totalCols) {
      uint8_t bits = getStringColumn(progmemStr, tc);
      for (uint8_t r = 0; r < 8; r++) {
        if (bits & (1 << r)) fb[r][sc] = brightness;
      }
    }
  }
  return (offset >= totalCols);
}

// =========================================================================================
// 9. DEBOUNCED TOUCH SENSOR ENGINE (ANALOG PIN A6, THRESHOLD > 512)
// =========================================================================================
bool isTouchPressed() {
  return analogRead(TOUCH_PIN) > 512;
}

TouchEvent processTouch() {
  static bool lastState = false;
  static uint32_t pressStart = 0;
  static uint32_t releaseTime = 0;
  static uint8_t tapCount = 0;
  static bool hold5sFired = false;

  uint32_t now = millis();
  bool current = isTouchPressed();
  TouchEvent event = EV_NONE;

  if (current && !lastState) {
    pressStart = now;
    hold5sFired = false;
  } else if (current && lastState) {
    uint32_t dur = now - pressStart;

    // Progressive Feedback Blinks on Top-Left Pixel [0][0]
    // 1s mark: 1 blink
    if (dur >= 1000 && dur < 1150) {
      fb[0][0] = 7;
    }
    // 3s mark: 2 blinks
    else if ((dur >= 3000 && dur < 3120) || (dur >= 3220 && dur < 3340)) {
      fb[0][0] = 7;
    }
    // 5s mark: immediate launch of Secrets Reel
    else if (dur >= 5000 && !hold5sFired) {
      hold5sFired = true;
      tapCount = 0;
      return EV_HOLD_5S;
    }

  } else if (!current && lastState) {
    uint32_t dur = now - pressStart;
    if (hold5sFired) {
      // Handled
    } else if (dur >= 3000 && dur < 5000) {
      tapCount = 0;
      event = EV_REL_3S_5S;
    } else if (dur >= 1000 && dur < 3000) {
      tapCount = 0;
      event = EV_REL_1S_3S;
    } else if (dur >= 25 && dur < 1000) {
      tapCount++;
      releaseTime = now;
    }
  } else if (!current && !lastState) {
    if (tapCount > 0 && (now - releaseTime > 300)) {
      if (tapCount == 1) event = EV_SINGLE_TAP;
      else if (tapCount == 2) event = EV_DOUBLE_TAP;
      else if (tapCount >= 3) event = EV_TRIPLE_TAP;
      tapCount = 0;
    }
  }

  lastState = current;
  return event;
}

// =========================================================================================
// 10. GLOBAL SYSTEM STATES
// =========================================================================================
uint8_t currentMode = 1;
uint8_t previousMode = 1;
bool isOff = false;
bool inStartup = true;
bool inSecretMode = false;
bool inLightShow = false;
bool inSecretsReel = false;
bool inGameOfLife = false;
bool modeReset = true;

// =========================================================================================
// 11. STARTUP ANIMATION (ARC REACTOR POWER-UP & SCROLL)
// =========================================================================================
void runStartupAnimation(TouchEvent ev) {
  static uint8_t stage = 0; // 0=Ring lightup, 1=Core ramp, 2=Pulse, 3=Scroll
  static uint32_t timer = 0;
  static uint8_t step = 0;
  static int16_t scOfs = -NUM_COLS;

  if (ev == EV_SINGLE_TAP || ev == EV_DOUBLE_TAP) {
    inStartup = false;
    modeReset = true;
    return;
  }

  int8_t startCol = (NUM_COLS - 8) / 2;
  const uint8_t ringR[12] = {1, 1, 1, 1, 2, 5, 6, 6, 6, 6, 5, 2};
  const uint8_t ringC[12] = {2, 3, 4, 5, 6, 6, 5, 4, 3, 2, 1, 1};

  switch (stage) {
    case 0: // Ring lights one pixel at a time (~1.2s)
      if (millis() - timer > 100) {
        timer = millis();
        int8_t sc = startCol + ringC[step];
        if (sc >= 0 && sc < NUM_COLS) fb[ringR[step]][sc] = 5;
        step++;
        if (step >= 12) {
          stage = 1;
          step = 0;
          timer = millis();
        }
      }
      break;

    case 1: // 2x2 Core ramps dark to full brightness with PWM easing (~1.2s)
      if (millis() - timer > 150) {
        timer = millis();
        step++;
        uint8_t c1 = NUM_COLS / 2 - 1;
        uint8_t c2 = NUM_COLS / 2;
        fb[3][c1] = step; fb[3][c2] = step;
        fb[4][c1] = step; fb[4][c2] = step;
        if (step >= 7) {
          stage = 2;
          timer = millis();
        }
      }
      break;

    case 2: // Bright Pulse flash (~350ms)
      fillFB(7);
      if (millis() - timer > 350) {
        stage = 3;
        scOfs = -NUM_COLS;
        timer = millis();
      }
      break;

    case 3: // Scroll "JARVIS ONLINE, SIR" with separate SCROLL_STEP_MS non-blocking timer
      if (millis() - timer >= SCROLL_STEP_MS) {
        timer = millis();
        if (renderScroller(MSG_STARTUP, scOfs, 7)) {
          inStartup = false;
          modeReset = true;
        } else {
          scOfs++;
        }
      }
      break;
  }
}

// =========================================================================================
// 12. SECRET MODE (JARVIS FORTUNE TELLER & EASTER EGGS)
// =========================================================================================
void runSecretMode(TouchEvent ev) {
  static uint8_t secState = 0; // 0=Intro Pulse, 1=Intro Scroll, 2=Wait/Idle, 3=Shake, 4=Answer/Egg
  static uint32_t timer = 0;
  static int16_t scOfs = -NUM_COLS;
  static const char* pickedStr = NULL;
  static const char* lastPickedStr = NULL;
  static uint8_t pickedType = 0; // 0=Normal, 1=Scanning, 2=Creeper, 3=Hadouken, 4=IronMan, 5=Glitch, 6=EggMsg
  static uint8_t animStep = 0;

  // Exit on Hold 1s or more back to previous mode
  if (ev == EV_REL_1S_3S || ev == EV_REL_3S_5S || ev == EV_HOLD_5S) {
    inSecretMode = false;
    secState = 0;
    modeReset = true;
    return;
  }

  // A tap while an answer is scrolling aborts the scroll and starts a fresh shake immediately
  if (secState == 4 && ev == EV_SINGLE_TAP) {
    secState = 3;
    timer = millis();
    randomSeed(analogRead(NOISE_PIN) + micros());
    return;
  }

  switch (secState) {
    case 0: // Intro: Pulsing Arc Reactor (~4s) with smooth PWM sine easing (1.5s period)
      if (millis() - timer < 4000) {
        float t = (millis() - timer) * 0.004188f; // 2*PI / 1500ms
        uint8_t coreB = 4 + (uint8_t)(sin(t) * 3.0f);
        uint8_t ringB = 1 + (uint8_t)(sin(t) * 2.0f);
        uint8_t rot = ((millis() - timer) / 300) % 12;
        drawArcReactor(coreB, ringB, rot);
      } else {
        secState = 1;
        scOfs = -NUM_COLS;
        timer = millis();
      }
      break;

    case 1: // Scroll "ASK JARVIS A QUESTION" once
      if (millis() - timer >= SCROLL_STEP_MS) {
        timer = millis();
        if (renderScroller(MSG_SECRET_PROMPT, scOfs, 7)) {
          secState = 2;
          clearFB();
        } else {
          scOfs++;
        }
      }
      break;

    case 2: // Idle Wait: dim breathing 2x2 core waiting for single tap
      {
        float t = millis() * 0.004f;
        uint8_t b = 1 + (uint8_t)(sin(t) * 1.5f + 1.5f);
        uint8_t c1 = NUM_COLS / 2 - 1, c2 = NUM_COLS / 2;
        clearFB();
        fb[3][c1] = b; fb[3][c2] = b; fb[4][c1] = b; fb[4][c2] = b;
      }
      if (ev == EV_SINGLE_TAP) {
        randomSeed(analogRead(NOISE_PIN) + micros());
        secState = 3;
        timer = millis();
      }
      break;

    case 3: // 1-Second Random Shake Flicker
      if (millis() - timer < 1000) {
        for (uint8_t r = 0; r < 8; r++) {
          for (uint8_t c = 0; c < NUM_COLS; c++) fb[r][c] = random(0, 8);
        }
      } else {
        timer = millis();
        scOfs = -NUM_COLS;
        animStep = 0;

        // Easter eggs: about 10% of taps (checked before the normal pool)
        if (random(0, 100) < 10) {
          uint8_t egg = random(0, 8);
          if (egg == 0) {
            pickedType = 2; // Creeper face
          } else if (egg == 1) {
            pickedType = 3; // Hadouken
          } else if (egg == 2) {
            pickedType = 4; // Iron Man
          } else if (egg == 3) {
            pickedType = 5; // Glitch detected
          } else if (egg == 4) {
            pickedType = 6; pickedStr = MSG_SITUATION;
          } else if (egg == 5) {
            pickedType = 6; pickedStr = MSG_PROTOCOL;
          } else if (egg == 6) {
            pickedType = 6; pickedStr = MSG_AWKWARD;
          } else {
            pickedType = 6; pickedStr = MSG_PRETEND;
          }
        } else {
          // Normal pool: 40% positive, 20% neutral, 40% negative
          uint8_t roll = random(0, 100);
          if (roll < 40) {
            // Positive
            pickedType = 0;
            const char* chosen = NULL;
            do {
              chosen = (const char*)pgm_read_ptr(&POS_ANSWERS[random(0, NUM_POS_ANSWERS)]);
            } while (chosen == lastPickedStr && NUM_POS_ANSWERS > 1);
            pickedStr = chosen;
            lastPickedStr = chosen;
          } else if (roll < 60) {
            // Neutral (13 text answers + 1 animated scanning)
            uint8_t neuRoll = random(0, NUM_NEU_ANSWERS + 1);
            if (neuRoll == NUM_NEU_ANSWERS) {
              pickedType = 1; // Scanning animation
            } else {
              pickedType = 0;
              const char* chosen = NULL;
              do {
                chosen = (const char*)pgm_read_ptr(&NEU_ANSWERS[neuRoll]);
              } while (chosen == lastPickedStr && NUM_NEU_ANSWERS > 1);
              pickedStr = chosen;
              lastPickedStr = chosen;
            }
          } else {
            // Negative
            pickedType = 0;
            const char* chosen = NULL;
            do {
              chosen = (const char*)pgm_read_ptr(&NEG_ANSWERS[random(0, NUM_NEG_ANSWERS)]);
            } while (chosen == lastPickedStr && NUM_NEG_ANSWERS > 1);
            pickedStr = chosen;
            lastPickedStr = chosen;
          }
        }
        secState = 4;
      }
      break;

    case 4: // Execute Answer or Easter Egg
      if (pickedType == 0 || pickedType == 6) { // Standard Scrolled Answer or Message Egg (at FORTUNE_SCROLL_MS = 45ms)
        if (millis() - timer >= FORTUNE_SCROLL_MS) {
          timer = millis();
          if (renderScroller(pickedStr, scOfs, 7)) {
            secState = 2; clearFB();
          } else scOfs++;
        }
      } else if (pickedType == 1) { // Animated SCANNING + 6 dots (250ms) + 1s hold + INCONCLUSIVE SIR
        if (animStep == 0) {
          if (millis() - timer >= FORTUNE_SCROLL_MS) {
            timer = millis();
            if (renderScroller(MSG_SCANNING, scOfs, 7)) {
              animStep = 1; timer = millis(); clearFB();
            } else scOfs++;
          }
        } else if (animStep >= 1 && animStep <= 6) {
          if (millis() - timer > 250) {
            timer = millis();
            if (animStep < NUM_COLS) fb[4][animStep] = 7;
            animStep++;
          }
        } else if (animStep == 7) {
          if (millis() - timer > 1000) {
            animStep = 8; scOfs = -NUM_COLS; timer = millis();
          }
        } else if (animStep == 8) {
          if (millis() - timer >= FORTUNE_SCROLL_MS) {
            timer = millis();
            if (renderScroller(MSG_INCONCLUSIVE, scOfs, 7)) {
              secState = 2; clearFB();
            } else scOfs++;
          }
        }
      } else if (pickedType == 2) { // Creeper face flicker + explosion + SSSSS... BOOM SIR
        if (animStep < 16) {
          if (millis() - timer > (180 - animStep * 10)) {
            timer = millis();
            animStep++;
            if (animStep % 2 == 0) drawBitmapCentered(ICON_CREEPER, 7);
            else clearFB();
          }
        } else if (animStep == 16) {
          fillFB(7); animStep = 17; timer = millis();
        } else if (animStep == 17) {
          if (millis() - timer > 30) {
            timer = millis();
            bool hasL = false;
            for (uint8_t r = 0; r < 8; r++) {
              for (uint8_t c = 0; c < NUM_COLS; c++) if (fb[r][c] > 0) { fb[r][c]--; hasL = true; }
            }
            if (!hasL) { animStep = 18; scOfs = -NUM_COLS; timer = millis(); }
          }
        } else if (animStep == 18) {
          if (millis() - timer >= FORTUNE_SCROLL_MS) {
            timer = millis();
            if (renderScroller(MSG_BOOM, scOfs, 7)) {
              secState = 2; clearFB();
            } else scOfs++;
          }
        }
      } else if (pickedType == 3) { // Hadouken 2-pixel fireball slide + HADOUKEN SIR
        if (animStep < NUM_COLS + 5) {
          if (millis() - timer > 30) {
            timer = millis();
            clearFB();
            int8_t fx = animStep - 2;
            if (fx >= 0 && fx < NUM_COLS) { fb[3][fx] = 7; fb[4][fx] = 7; }
            if (fx - 1 >= 0 && fx - 1 < NUM_COLS) { fb[3][fx - 1] = 4; fb[4][fx - 1] = 4; }
            if (fx - 2 >= 0 && fx - 2 < NUM_COLS) { fb[3][fx - 2] = 2; fb[4][fx - 2] = 2; }
            animStep++;
          }
        } else if (animStep >= NUM_COLS + 5) {
          if (millis() - timer >= FORTUNE_SCROLL_MS) {
            timer = millis();
            if (renderScroller(MSG_HADOUKEN, scOfs, 7)) {
              secState = 2; clearFB();
            } else scOfs++;
          }
        }
      } else if (pickedType == 4) { // I AM IRON MAN SIR with Arc Reactor pulsing behind
        if (millis() - timer >= FORTUNE_SCROLL_MS) {
          timer = millis();
          float t = millis() * 0.005f;
          uint8_t coreB = 2 + (uint8_t)(sin(t) * 2.0f);
          drawArcReactor(coreB, 1, (millis() / 200) % 12);
          int16_t totalCols = getStringWidth(MSG_IRON_MAN);
          for (int8_t sc = 0; sc < NUM_COLS; sc++) {
            int16_t tc = scOfs + sc;
            if (tc >= 0 && tc < totalCols) {
              uint8_t b = getStringColumn(MSG_IRON_MAN, tc);
              for (uint8_t r = 0; r < 8; r++) if (b & (1 << r)) fb[r][sc] = 7;
            }
          }
          scOfs++;
          if (scOfs >= totalCols) { secState = 2; clearFB(); }
        }
      } else if (pickedType == 5) { // Glitch: GLITCH DETECTED... -> 1s random noise -> 3 fast flickers -> REBOOTING... ASK AGAIN SIR
        if (animStep == 0) {
          if (millis() - timer >= FORTUNE_SCROLL_MS) {
            timer = millis();
            if (renderScroller(MSG_GLITCH, scOfs, 7)) {
              animStep = 1; timer = millis(); clearFB();
            } else scOfs++;
          }
        } else if (animStep == 1) { // 1 second random pixel noise
          for (uint8_t r = 0; r < 8; r++) {
            for (uint8_t c = 0; c < NUM_COLS; c++) fb[r][c] = random(0, 8);
          }
          if (millis() - timer > 1000) { animStep = 2; timer = millis(); }
        } else if (animStep >= 2 && animStep <= 7) { // 3 fast flickers
          if (millis() - timer > 80) {
            timer = millis();
            animStep++;
            if (animStep % 2 == 0) fillFB(7);
            else clearFB();
            if (animStep > 7) { animStep = 8; scOfs = -NUM_COLS; timer = millis(); }
          }
        } else if (animStep == 8) { // Scroll REBOOTING... ASK AGAIN SIR
          if (millis() - timer >= FORTUNE_SCROLL_MS) {
            timer = millis();
            if (renderScroller(MSG_REBOOTING, scOfs, 7)) {
              secState = 2; clearFB();
            } else scOfs++;
          }
        }
      }
      break;
  }
}

// =========================================================================================
// 13. SECRETS REEL (PLAYS SEQUENTIALLY, 1s HOLD EXITS, TAP SKIPS)
// =========================================================================================
void runSecretsReel(TouchEvent ev) {
  static uint8_t reelStage = 0; // 0=Reactor, 1=Creeper, 2=Fireball, 3=IronMan, 4=Heart
  static uint32_t timer = 0;
  static int16_t scOfs = -NUM_COLS;
  static uint8_t subStep = 0;

  // Hold 1s or more exits Secrets Reel immediately
  if (ev == EV_REL_1S_3S || ev == EV_REL_3S_5S || ev == EV_HOLD_5S) {
    inSecretsReel = false;
    reelStage = 0;
    modeReset = true;
    return;
  }

  // Single Tap skips current reel item
  if (ev == EV_SINGLE_TAP) {
    reelStage++;
    timer = millis();
    scOfs = -NUM_COLS;
    subStep = 0;
    clearFB();
    if (reelStage > 4) {
      inSecretsReel = false;
      reelStage = 0;
      modeReset = true;
      return;
    }
  }

  switch (reelStage) {
    case 0: // 1. Arc Reactor Pulse (3s) with smooth sine easing
      if (millis() - timer < 3000) {
        float t = (millis() - timer) * 0.005f;
        drawArcReactor(4 + (uint8_t)(sin(t) * 3), 2, (millis() / 250) % 12);
      } else {
        reelStage++; timer = millis(); subStep = 0;
      }
      break;

    case 1: // 2. Creeper Flicker & Explosion + "SSSSS... BOOM SIR"
      if (subStep < 16) {
        if (millis() - timer > (180 - subStep * 10)) {
          timer = millis();
          subStep++;
          if (subStep % 2 == 0) drawBitmapCentered(ICON_CREEPER, 7);
          else clearFB();
        }
      } else if (subStep == 16) {
        fillFB(7); subStep = 17; timer = millis();
      } else if (subStep == 17) {
        if (millis() - timer > 30) {
          timer = millis();
          bool hasL = false;
          for (uint8_t r = 0; r < 8; r++) {
            for (uint8_t c = 0; c < NUM_COLS; c++) if (fb[r][c] > 0) { fb[r][c]--; hasL = true; }
          }
          if (!hasL) { subStep = 18; scOfs = -NUM_COLS; timer = millis(); }
        }
      } else if (subStep == 18) {
        if (millis() - timer >= SCROLL_STEP_MS) {
          timer = millis();
          if (renderScroller(MSG_BOOM, scOfs, 7)) {
            reelStage++; timer = millis(); subStep = 0; scOfs = -NUM_COLS;
          } else scOfs++;
        }
      }
      break;

    case 2: // 3. Fireball slide + "HADOUKEN SIR"
      if (subStep < NUM_COLS + 5) {
        if (millis() - timer > 30) {
          timer = millis();
          clearFB();
          int8_t fx = subStep - 2;
          if (fx >= 0 && fx < NUM_COLS) { fb[3][fx] = 7; fb[4][fx] = 7; }
          if (fx - 1 >= 0 && fx - 1 < NUM_COLS) { fb[3][fx - 1] = 4; fb[4][fx - 1] = 4; }
          subStep++;
        }
      } else if (subStep >= NUM_COLS + 5) {
        if (millis() - timer >= SCROLL_STEP_MS) {
          timer = millis();
          if (renderScroller(MSG_HADOUKEN, scOfs, 7)) {
            reelStage++; timer = millis(); subStep = 0; scOfs = -NUM_COLS;
          } else scOfs++;
        }
      }
      break;

    case 3: // 4. "I AM IRON MAN SIR" with Arc Reactor background
      if (millis() - timer >= SCROLL_STEP_MS) {
        timer = millis();
        drawArcReactor(3, 1, (millis() / 250) % 12);
        int16_t totalCols = getStringWidth(MSG_IRON_MAN);
        for (int8_t sc = 0; sc < NUM_COLS; sc++) {
          int16_t tc = scOfs + sc;
          if (tc >= 0 && tc < totalCols) {
            uint8_t b = getStringColumn(MSG_IRON_MAN, tc);
            for (uint8_t r = 0; r < 8; r++) if (b & (1 << r)) fb[r][sc] = 7;
          }
        }
        scOfs++;
        if (scOfs >= totalCols) {
          reelStage++; timer = millis(); scOfs = -NUM_COLS; subStep = 0;
        }
      }
      break;

    case 4: // 5. Heart Beating Twice with easing
      if (millis() - timer > 30) {
        timer = millis();
        subStep++;
        uint8_t phase = subStep % 32;
        uint8_t b = 1;
        if ((phase >= 2 && phase <= 8) || (phase >= 12 && phase <= 18)) b = 7;
        drawBitmapCentered(ICON_HEART, b);
        if (subStep >= 64) {
          inSecretsReel = false;
          reelStage = 0;
          modeReset = true;
        }
      }
      break;
  }
}

// =========================================================================================
// 14. CUSTOM CHOREOGRAPHED LIGHT SHOW (13 UNIQUE STAGES, ~70s TOTAL, 100% BESPOKE FX)
// =========================================================================================
#define NUM_SHOW_SCENES 13

const uint16_t SHOW_DURATIONS[NUM_SHOW_SCENES] PROGMEM = {
  4500, // 0: Spark Ignition
  5000, // 1: Center-Out Optical Shutter
  5000, // 2: Dual Laser Crossfire
  5000, // 3: Strobe Inversion Curtain
  5500, // 4: Corner Warp Vortex
  5500, // 5: Mirror Equalizer Beat-Drop
  5500, // 6: Diamond Iris Expansion
  5500, // 7: Liquid Drip & Splash
  5000, // 8: High-Voltage Electric Arc
  5000, // 9: Scanning Barcode
  6000, // 10: 3-Speed Warp Drive Tunnel
  5500, // 11: Supernova Detonation
  8000  // 12: Neon Curtain Close & Sign-Off (runs until scroll completes)
};

static void fadeMatrix(uint8_t amount) {
  for (uint8_t r = 0; r < 8; r++) {
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      fb[r][c] = (fb[r][c] > amount) ? (fb[r][c] - amount) : 0;
    }
  }
}

void runLightShow(TouchEvent ev) {
  static uint8_t scene = 0;
  static uint32_t sceneStart = 0;
  static uint32_t stepT = 0;
  static uint16_t step = 0;
  static bool sceneReset = true;
  static int16_t scOfs = -NUM_COLS;

  // Shared lightweight particle buffers for light show effects
  static int16_t px[14], py[14];
  static int8_t  vx[14], vy[14];

  // Hold 1s or more exits Light Show immediately back to previousMode
  if (ev == EV_REL_1S_3S || ev == EV_REL_3S_5S || ev == EV_HOLD_5S) {
    inLightShow = false;
    scene = 0;
    sceneStart = 0;
    sceneReset = true;
    modeReset = true;
    return;
  }

  // Single Tap skips immediately to next stage
  if (ev == EV_SINGLE_TAP) {
    scene++;
    if (scene >= NUM_SHOW_SCENES) {
      inLightShow = false;
      scene = 0;
      sceneStart = 0;
      sceneReset = true;
      modeReset = true;
      return;
    }
    sceneStart = millis();
    sceneReset = true;
    step = 0;
    scOfs = -NUM_COLS;
    clearFB();
    return;
  }

  uint32_t now = millis();
  if (sceneStart == 0) {
    sceneStart = now;
    scene = 0;
    sceneReset = true;
    step = 0;
    scOfs = -NUM_COLS;
  }

  uint32_t elapsed = now - sceneStart;
  if (scene < NUM_SHOW_SCENES - 1) {
    uint16_t dur = pgm_read_word(&SHOW_DURATIONS[scene]);
    if (elapsed >= dur) {
      scene++;
      sceneStart = now;
      sceneReset = true;
      step = 0;
      scOfs = -NUM_COLS;
      clearFB();
      elapsed = 0;
    }
  }

  bool rst = sceneReset;
  sceneReset = false;
  uint8_t midL = NUM_COLS / 2 - 1;
  uint8_t midR = NUM_COLS / 2;

  switch (scene) {
    case 0: // 0. Spark Ignition: erratic darting spark locks into 2x2 center core
      if (rst) { stepT = now; step = 0; px[0] = 0; py[0] = 0; clearFB(); }
      if (now - stepT >= 45) {
        stepT = now;
        step++;
        fadeMatrix(2);
        if (elapsed < 3200) {
          px[0] = (px[0] + random(1, NUM_COLS)) % NUM_COLS;
          py[0] = (py[0] + random(1, 8)) % 8;
          fb[py[0]][px[0]] = 7;
        } else {
          uint8_t coreB = constrain(1 + (elapsed - 3200) / 180, 1, 7);
          fb[3][midL] = coreB; fb[3][midR] = coreB;
          fb[4][midL] = coreB; fb[4][midR] = coreB;
        }
      }
      break;

    case 1: // 1. Center-Out Optical Shutter: twin vertical bars explode & snap inward
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 55) {
        stepT = now;
        fadeMatrix(3);
        uint8_t halfSpan = NUM_COLS / 2;
        uint8_t pos = step % (halfSpan * 2);
        uint8_t dist = (pos < halfSpan) ? pos : (halfSpan * 2 - 1 - pos);
        int8_t cL = midL - dist;
        int8_t cR = midR + dist;
        for (uint8_t r = 0; r < 8; r++) {
          if (cL >= 0 && cL < NUM_COLS) fb[r][cL] = 7;
          if (cR >= 0 && cR < NUM_COLS) fb[r][cR] = 7;
        }
        step++;
      }
      break;

    case 2: // 2. Dual Laser Crossfire: two intense beams sweeping opposite diagonals
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 40) {
        stepT = now;
        fadeMatrix(2);
        int8_t diagA = (step % (NUM_COLS + 8)) - 4;
        int8_t diagB = (NUM_COLS + 3) - (step % (NUM_COLS + 8));
        for (int8_t r = 0; r < 8; r++) {
          int8_t c1 = diagA + (r / 2);
          int8_t c2 = diagB - (r / 2);
          if (c1 >= 0 && c1 < NUM_COLS) fb[r][c1] = 7;
          if (c2 >= 0 && c2 < NUM_COLS) fb[r][c2] = 7;
        }
        step++;
      }
      break;

    case 3: // 3. Strobe Inversion Curtain: top/bottom halves slam inward & invert
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 95) {
        stepT = now;
        uint8_t ph = step % 8;
        clearFB();
        if (ph < 4) {
          uint8_t rowT = ph;
          uint8_t rowB = 7 - ph;
          for (uint8_t c = 0; c < NUM_COLS; c++) {
            fb[rowT][c] = 7;
            fb[rowB][c] = 7;
          }
        } else {
          bool topHalf = (ph % 2 == 0);
          uint8_t rStart = topHalf ? 0 : 4;
          for (uint8_t r = rStart; r < rStart + 4; r++) {
            for (uint8_t c = 0; c < NUM_COLS; c++) {
              if ((r + c) % 2 == 0) fb[r][c] = 7;
            }
          }
        }
        step++;
      }
      break;

    case 4: // 4. Corner Warp Vortex: 4 corner dots spiral inward toward core
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 50) {
        stepT = now;
        fadeMatrix(2);
        uint8_t ring = (step / 4) % 4;
        uint8_t s = step % 4;
        uint8_t rMin = ring, rMax = 7 - ring;
        uint8_t cMin = ring, cMax = NUM_COLS - 1 - ring;
        uint8_t dr = (rMax - rMin) * s / 3;
        uint8_t dc = (cMax - cMin) * s / 3;
        fb[rMin][cMin + dc] = 7;
        fb[rMin + dr][cMax] = 7;
        fb[rMax][cMax - dc] = 7;
        fb[rMax - dr][cMin] = 7;
        step++;
      }
      break;

    case 5: // 5. Mirror Equalizer Beat-Drop: symmetric bars punch inward on beat
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 60) {
        stepT = now;
        bool isBeat = ((step % 8) == 0);
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          if (isBeat) {
            px[c] = random(2, 5);
          } else if (step % 2 == 0 && px[c] > 0) {
            px[c]--;
          }
        }
        clearFB();
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          for (int8_t h = 0; h < px[c]; h++) {
            fb[h][c] = (h == px[c] - 1) ? 7 : 4;
            fb[7 - h][c] = (h == px[c] - 1) ? 7 : 4;
          }
        }
        step++;
      }
      break;

    case 6: // 6. Diamond Iris Expansion: smooth PWM-shaded concentric diamonds
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 45) {
        stepT = now;
        float radius = (step % 18) * 0.65f;
        float cx = (NUM_COLS - 1) * 0.5f;
        for (uint8_t r = 0; r < 8; r++) {
          for (uint8_t c = 0; c < NUM_COLS; c++) {
            float d = fabs(r - 3.5f) + fabs(c - cx);
            float diff = fabs(d - radius);
            if (diff < 0.7f) fb[r][c] = 7;
            else if (diff < 1.4f) fb[r][c] = 4;
            else if (diff < 2.1f) fb[r][c] = 1;
            else fb[r][c] = 0;
          }
        }
        step++;
      }
      break;

    case 7: // 7. Liquid Drip & Splash: droplets fall & burst sideways on floor
      if (rst) {
        stepT = now; clearFB();
        for (uint8_t i = 0; i < 4; i++) {
          px[i] = random(0, NUM_COLS);
          py[i] = -random(0, 6);
          vx[i] = 0;
        }
      }
      if (now - stepT >= 55) {
        stepT = now;
        fadeMatrix(2);
        for (uint8_t i = 0; i < 4; i++) {
          if (vx[i] == 0) {
            py[i]++;
            if (py[i] >= 0 && py[i] < 8) fb[py[i]][px[i]] = 7;
            if (py[i] >= 7) vx[i] = 1; // Trigger splash
          } else {
            int8_t sp = vx[i];
            if (px[i] - sp >= 0) fb[7][px[i] - sp] = 6 - sp;
            if (px[i] + sp < NUM_COLS) fb[7][px[i] + sp] = 6 - sp;
            vx[i]++;
            if (vx[i] > 3) {
              px[i] = random(0, NUM_COLS);
              py[i] = -random(0, 4);
              vx[i] = 0;
            }
          }
        }
      }
      break;

    case 8: // 8. High-Voltage Electric Arc: jagged lightning strikes across matrix
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 35) {
        stepT = now;
        fadeMatrix(2);
        if ((step % 5) == 0) {
          int8_t r = random(1, 7);
          for (uint8_t c = 0; c < NUM_COLS; c++) {
            fb[r][c] = 7;
            r = constrain(r + random(-1, 2), 0, 7);
          }
        }
        step++;
      }
      break;

    case 9: // 9. Scanning Barcode: multi-density vertical curtains whipping L<->R
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (now - stepT >= 45) {
        stepT = now;
        fadeMatrix(3);
        int8_t head = step % (NUM_COLS * 2);
        if (head >= NUM_COLS) head = (NUM_COLS * 2 - 1) - head;
        for (uint8_t r = 0; r < 8; r++) {
          fb[r][head] = 7;
          int8_t echo = (head + 3) % NUM_COLS;
          if ((r + step) % 2 == 0) fb[r][echo] = 5;
        }
        step++;
      }
      break;

    case 10: // 10. 3-Speed Warp Drive Tunnel: accelerating concentric rectangles
      if (rst) { stepT = now; step = 0; clearFB(); }
      {
        uint16_t gearDelay = (elapsed < 2000) ? 85 : ((elapsed < 4000) ? 45 : 22);
        if (now - stepT >= gearDelay) {
          stepT = now;
          fadeMatrix(3);
          uint8_t ring = step % 4;
          int8_t rMin = 3 - ring, rMax = 4 + ring;
          int8_t cMin = midL - ring - (ring > 1 ? 1 : 0);
          int8_t cMax = midR + ring + (ring > 1 ? 1 : 0);
          cMin = constrain(cMin, 0, NUM_COLS - 1);
          cMax = constrain(cMax, 0, NUM_COLS - 1);
          for (int8_t c = cMin; c <= cMax; c++) {
            fb[rMin][c] = 7;
            fb[rMax][c] = 7;
          }
          for (int8_t r = rMin; r <= rMax; r++) {
            fb[r][cMin] = 7;
            fb[r][cMax] = 7;
          }
          step++;
        }
      }
      break;

    case 11: // 11. Supernova Detonation: 3 strobe pops -> collapse -> 14-spark scatter
      if (rst) { stepT = now; step = 0; clearFB(); }
      if (elapsed < 1200) {
        if (now - stepT >= 100) {
          stepT = now;
          if (step % 2 == 0) fillFB(7);
          else clearFB();
          step++;
        }
      } else if (elapsed < 1800) {
        clearFB();
        fb[3][midL] = 7; fb[4][midR] = 7;
        step = 0;
      } else {
        if (step == 0) {
          for (uint8_t i = 0; i < 14; i++) {
            px[i] = (NUM_COLS * 8); // Fixed point 1/16 pixel
            py[i] = 64;
            vx[i] = random(-10, 11);
            vy[i] = random(-9, 10);
            if (vx[i] == 0 && vy[i] == 0) vx[i] = 6;
          }
          step = 1;
        }
        if (now - stepT >= 40) {
          stepT = now;
          fadeMatrix(2);
          for (uint8_t i = 0; i < 14; i++) {
            px[i] += vx[i];
            py[i] += vy[i];
            int8_t gx = px[i] >> 4;
            int8_t gy = py[i] >> 4;
            if (gx >= 0 && gx < NUM_COLS && gy >= 0 && gy < 8) fb[gy][gx] = 7;
          }
        }
      }
      break;

    case 12: // 12. Neon Curtain Close & Sign-Off Scroll "THAT'S ALL, SIR"
      if (elapsed < 700) {
        if (now - stepT >= 80) {
          stepT = now;
          uint8_t row = elapsed / 85;
          if (row < 8) {
            for (uint8_t c = 0; c < NUM_COLS; c++) fb[row][c] = 0;
          }
        }
      } else {
        if (now - stepT >= FORTUNE_SCROLL_MS) {
          stepT = now;
          if (renderScroller(MSG_THATS_ALL, scOfs, 7)) {
            inLightShow = false;
            scene = 0;
            sceneStart = 0;
            sceneReset = true;
            modeReset = true;
          } else {
            scOfs++;
          }
        }
      }
      break;
  }
}

// =========================================================================================
// 15. 28 CRISP BINARY ON/OFF ANIMATION MODES (HIGH REFRESH, 0 PWM/FADING)
// =========================================================================================

// Helper for perimeter modes (8 rows x NUM_COLS: 2*NUM_COLS + 12 perimeter LEDs)
void plotPerimeterPixel(uint8_t p) {
  uint8_t perimTotal = 2 * NUM_COLS + 12;
  p = p % perimTotal;
  if (p < NUM_COLS) {
    fb[0][p] = 7;
  } else if (p < NUM_COLS + 6) {
    fb[1 + (p - NUM_COLS)][NUM_COLS - 1] = 7;
  } else if (p < 2 * NUM_COLS + 6) {
    fb[7][(NUM_COLS - 1) - (p - (NUM_COLS + 6))] = 7;
  } else {
    fb[6 - (p - (2 * NUM_COLS + 6))][0] = 7;
  }
}

// 1. Beating Heart (Realistic Lub-Dub double-pulse: small -> full -> rest)
void mode1_BeatingHeart(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  if (reset) { lastT = millis(); step = 0; clearFB(); }
  if (millis() - lastT >= 40) {
    lastT = millis();
    step = (step + 1) % 25; // 25 * 40ms = 1000ms heartbeat cycle (~60 bpm)
    if (step <= 1) {
      drawBitmapCentered(ICON_HEART_SMALL, 7);
    } else if (step >= 2 && step <= 4) {
      drawBitmapCentered(ICON_HEART, 7); // First pulse (Lub)
    } else if (step >= 5 && step <= 6) {
      drawBitmapCentered(ICON_HEART_SMALL, 7);
    } else if (step >= 7 && step <= 10) {
      drawBitmapCentered(ICON_HEART, 7); // Second pulse (Dub)
    } else if (step >= 11 && step <= 13) {
      drawBitmapCentered(ICON_HEART_SMALL, 7);
    } else {
      clearFB(); // Rest period
    }
  }
}

// 2. Broken Heart (Whole heart splits down the middle, separates, snaps back)
void mode2_BrokenHeart(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t phase = 0;
  if (reset) { lastT = millis(); phase = 0; clearFB(); }
  if (millis() - lastT >= 120) {
    lastT = millis();
    phase = (phase + 1) % 16;
    clearFB();
    int8_t startCol = (NUM_COLS - 8) / 2;
    int8_t shift = 0;
    if (phase >= 6 && phase <= 7) shift = 1;
    else if (phase >= 8 && phase <= 12) shift = 2;
    else if (phase >= 13 && phase <= 14) shift = 1;
    else shift = 0;

    for (uint8_t r = 0; r < 8; r++) {
      uint8_t b = pgm_read_byte(&ICON_HEART[r]);
      for (uint8_t c = 0; c < 8; c++) {
        if (b & (1 << (7 - c))) {
          int8_t sc = (startCol + c) + ((c < 4) ? -shift : shift);
          if (sc >= 0 && sc < NUM_COLS) fb[r][sc] = 7;
        }
      }
    }
  }
}

// 3. Heart Fill Up (Hollow heart fills bottom-up, single flash pulse, drains down)
void mode3_HeartFillUp(bool reset) {
  static uint32_t lastT = 0;
  static int8_t fillRow = 8;
  static bool draining = false;
  static bool flash = false;
  if (reset) { lastT = millis(); fillRow = 8; draining = false; flash = false; clearFB(); }
  if (millis() - lastT >= 90) {
    lastT = millis();
    if (flash) {
      flash = false;
      draining = true;
      fillRow = 1;
      return;
    }
    if (!draining) {
      fillRow--;
      if (fillRow < 1) {
        flash = true;
        fillFB(7); // Single flash pulse when full
        return;
      }
    } else {
      fillRow++;
      if (fillRow > 8) {
        draining = false;
        fillRow = 8;
      }
    }
    clearFB();
    int8_t startCol = (NUM_COLS - 8) / 2;
    for (uint8_t r = 0; r < 8; r++) {
      uint8_t b_out = pgm_read_byte(&ICON_HEART_OUTLINE[r]);
      uint8_t b_fill = pgm_read_byte(&ICON_HEART[r]);
      uint8_t b = (r >= fillRow) ? b_fill : b_out;
      for (uint8_t c = 0; c < 8; c++) {
        if (b & (1 << (7 - c))) {
          int8_t sc = startCol + c;
          if (sc >= 0 && sc < NUM_COLS) fb[r][sc] = 7;
        }
      }
    }
  }
}

// 4. Voice Waveform (10 symmetrical vertical bars bouncing outward with speech bursts & pauses)
void mode4_VoiceWaveform(bool reset) {
  static uint32_t lastT = 0;
  static uint16_t tick = 0;
  if (reset) { lastT = millis(); tick = 0; clearFB(); }
  if (millis() - lastT >= 35) {
    lastT = millis();
    tick = (tick + 1) % 90; // ~3.15s total cycle
    clearFB();
    bool quiet = (tick > 70); // Brief speech pause
    uint8_t centerH = quiet ? 1 : random(2, 5);
    for (int8_t i = 0; i < NUM_COLS / 2; i++) {
      int8_t cLeft = (NUM_COLS / 2 - 1) - i;
      int8_t cRight = (NUM_COLS / 2) + i;
      int8_t h = quiet ? 1 : constrain(centerH - i + random(0, 2), 1, 4);
      for (int8_t r = 4 - h; r < 4 + h; r++) {
        if (r >= 0 && r < 8) {
          if (cLeft >= 0 && cLeft < NUM_COLS) fb[r][cLeft] = 7;
          if (cRight >= 0 && cRight < NUM_COLS) fb[r][cRight] = 7;
        }
      }
    }
  }
}

// 5. Telemetry ECG (Sharp 1-pixel line scrolling R-to-L with flatline & tall spikes)
void mode5_TelemetryECG(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  const uint8_t ecgPattern[20] = {
    4, 4, 4, 4, 3, 4, 5, 0, 7, 4, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4
  };
  if (reset) {
    lastT = millis(); step = 0; clearFB();
    for (uint8_t c = 0; c < NUM_COLS; c++) fb[4][c] = 7;
  }
  if (millis() - lastT >= 50) {
    lastT = millis();
    step = (step + 1) % 20;
    for (uint8_t c = 0; c < NUM_COLS - 1; c++) {
      for (uint8_t r = 0; r < 8; r++) fb[r][c] = fb[r][c + 1];
    }
    for (uint8_t r = 0; r < 8; r++) fb[r][NUM_COLS - 1] = 0;
    fb[ecgPattern[step]][NUM_COLS - 1] = 7;
  }
}

// 6. Radar Sweep (Vertical scan line sweeping cols 0-9, illuminating blinking target blips)
void mode6_RadarSweep(bool reset) {
  static uint32_t lastT = 0;
  static int8_t sweepCol = 0;
  static uint8_t blip1Timer = 0, blip2Timer = 0, blip3Timer = 0;
  if (reset) { lastT = millis(); sweepCol = 0; blip1Timer = blip2Timer = blip3Timer = 0; clearFB(); }
  if (millis() - lastT >= 60) {
    lastT = millis();
    clearFB();
    sweepCol++;
    if (sweepCol >= NUM_COLS) sweepCol = 0;

    if (sweepCol == 2) blip1Timer = 14;
    if (sweepCol == 7) blip2Timer = 14;
    if (sweepCol == (NUM_COLS > 8 ? 8 : 6)) blip3Timer = 14;

    if (blip1Timer > 0) {
      blip1Timer--;
      if ((blip1Timer / 2) % 2 == 0) fb[2][2] = 7;
    }
    if (blip2Timer > 0) {
      blip2Timer--;
      if ((blip2Timer / 2) % 2 == 0) fb[5][7] = 7;
    }
    if (blip3Timer > 0) {
      blip3Timer--;
      uint8_t c3 = (NUM_COLS > 8 ? 8 : 6);
      if ((blip3Timer / 2) % 2 == 0) fb[1][c3] = 7;
    }

    for (uint8_t r = 0; r < 8; r++) fb[r][sweepCol] = 7;
  }
}

// 7. Lock-On Reticle (4 corner brackets snap inward toward 2x2 target diamond, blink twice, reset)
void mode7_LockOnReticle(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  if (reset) { lastT = millis(); step = 0; clearFB(); }
  if (millis() - lastT >= 80) {
    lastT = millis();
    step = (step + 1) % 18;
    clearFB();

    uint8_t c1 = NUM_COLS / 2 - 1, c2 = NUM_COLS / 2;
    fb[2][c1] = 7; fb[2][c2] = 7;
    fb[5][c1] = 7; fb[5][c2] = 7;
    fb[3][c1 - 1] = 7; fb[3][c2 + 1] = 7;
    fb[4][c1 - 1] = 7; fb[4][c2 + 1] = 7;

    int8_t dist = 0;
    bool showBrackets = true;
    if (step <= 3) {
      dist = 3 - step;
    } else if (step <= 11) {
      dist = 0;
      if (step == 5 || step == 6 || step == 8 || step == 9) showBrackets = false; // Blink twice
    } else {
      dist = step - 11;
      if (dist > 3) dist = 3;
    }

    if (showBrackets) {
      int8_t rTop = 2 - dist, rBot = 5 + dist;
      int8_t cLeft = (c1 - 1) - dist, cRight = (c2 + 1) + dist;
      if (rTop >= 0 && rTop < 8 && cLeft >= 0 && cLeft < NUM_COLS) fb[rTop][cLeft] = 7;
      if (rTop + 1 >= 0 && rTop + 1 < 8 && cLeft >= 0 && cLeft < NUM_COLS) fb[rTop + 1][cLeft] = 7;
      if (rTop >= 0 && rTop < 8 && cLeft + 1 >= 0 && cLeft + 1 < NUM_COLS) fb[rTop][cLeft + 1] = 7;

      if (rTop >= 0 && rTop < 8 && cRight >= 0 && cRight < NUM_COLS) fb[rTop][cRight] = 7;
      if (rTop + 1 >= 0 && rTop + 1 < 8 && cRight >= 0 && cRight < NUM_COLS) fb[rTop + 1][cRight] = 7;
      if (rTop >= 0 && rTop < 8 && cRight - 1 >= 0 && cRight - 1 < NUM_COLS) fb[rTop][cRight - 1] = 7;

      if (rBot >= 0 && rBot < 8 && cLeft >= 0 && cLeft < NUM_COLS) fb[rBot][cLeft] = 7;
      if (rBot - 1 >= 0 && rBot - 1 < 8 && cLeft >= 0 && cLeft < NUM_COLS) fb[rBot - 1][cLeft] = 7;
      if (rBot >= 0 && rBot < 8 && cLeft + 1 >= 0 && cLeft + 1 < NUM_COLS) fb[rBot][cLeft + 1] = 7;

      if (rBot >= 0 && rBot < 8 && cRight >= 0 && cRight < NUM_COLS) fb[rBot][cRight] = 7;
      if (rBot - 1 >= 0 && rBot - 1 < 8 && cRight >= 0 && cRight < NUM_COLS) fb[rBot - 1][cRight] = 7;
      if (rBot >= 0 && rBot < 8 && cRight - 1 >= 0 && cRight - 1 < NUM_COLS) fb[rBot][cRight - 1] = 7;
    }
  }
}

// 8. Particle Orbit (Solid 2x2 center core with 2 opposing electrons orbiting perimeter)
void mode8_ParticleOrbit(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t pos = 0;
  if (reset) { lastT = millis(); pos = 0; clearFB(); }
  if (millis() - lastT >= 35) {
    lastT = millis();
    clearFB();
    uint8_t c1 = NUM_COLS / 2 - 1, c2 = NUM_COLS / 2;
    fb[3][c1] = 7; fb[3][c2] = 7;
    fb[4][c1] = 7; fb[4][c2] = 7;

    uint8_t perimTotal = 2 * NUM_COLS + 12;
    pos = (pos + 1) % perimTotal;
    plotPerimeterPixel(pos);
    plotPerimeterPixel((pos + perimTotal / 2) % perimTotal);
  }
}

// 9. Repulsor Charge (4 corner diagonals race inward to 2x2 center, triggering double flash)
void mode9_RepulsorCharge(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  if (reset) { lastT = millis(); step = 0; clearFB(); }
  if (millis() - lastT >= 60) {
    lastT = millis();
    step = (step + 1) % 12;
    clearFB();
    uint8_t c1 = NUM_COLS / 2 - 1, c2 = NUM_COLS / 2;

    if (step <= 3) {
      int8_t r = step;
      int8_t cL = step;
      int8_t cR = (NUM_COLS - 1) - step;
      if (r < 8 && cL < NUM_COLS) fb[r][cL] = 7;
      if (r < 8 && cR >= 0) fb[r][cR] = 7;
      if (7 - r >= 0 && cL < NUM_COLS) fb[7 - r][cL] = 7;
      if (7 - r >= 0 && cR >= 0) fb[7 - r][cR] = 7;
    } else if (step == 4) {
      fb[3][c1] = 7; fb[3][c2] = 7;
      fb[4][c1] = 7; fb[4][c2] = 7;
    } else if (step == 5 || step == 7) {
      fillFB(7); // Flash
    } else {
      clearFB();
    }
  }
}

// 10. Double Helix DNA (Interlocking strands scrolling from top to bottom with connecting rungs)
void mode10_DoubleHelixDNA(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  if (reset) { lastT = millis(); step = 0; clearFB(); }
  if (millis() - lastT >= 45) {
    lastT = millis();
    step = (step + 1) % 16;
    clearFB();

    float cx = (NUM_COLS - 1) / 2.0f;
    float maxAmp = cx - 0.7f;
    float phase = step * (3.14159f / 8.0f);

    for (uint8_t r = 0; r < 8; r++) {
      // Flow from top (row 0) to bottom (row 7)
      float ang = (r * 0.75f) - phase;
      int8_t c1 = (int8_t)(cx + sin(ang) * maxAmp + 0.5f);
      int8_t c2 = (int8_t)(cx - sin(ang) * maxAmp + 0.5f);
      c1 = constrain(c1, 0, NUM_COLS - 1);
      c2 = constrain(c2, 0, NUM_COLS - 1);

      // Strand points
      fb[r][c1] = 7;
      fb[r][c2] = 7;

      // Horizontal connecting base-pair rungs moving down
      if ((r + (16 - (step % 3))) % 3 == 0) {
        int8_t cMin = min(c1, c2);
        int8_t cMax = max(c1, c2);
        for (int8_t c = cMin; c <= cMax; c++) fb[r][c] = 7;
      }
    }
  }
}

// 11. Artificial Horizon (10-column horizon line tilting smoothly around center reference dot)
void mode11_ArtificialHorizon(bool reset) {
  static uint32_t lastT = 0;
  static float angle = 0;
  if (reset) { lastT = millis(); angle = 0; clearFB(); }
  if (millis() - lastT >= 40) {
    lastT = millis();
    angle += 0.08f;
    clearFB();
    uint8_t c1 = NUM_COLS / 2 - 1, c2 = NUM_COLS / 2;
    fb[3][c1] = 7; fb[3][c2] = 7;
    fb[4][c1] = 7; fb[4][c2] = 7;

    float slope = sin(angle) * 0.55f;
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      int8_t r = (int8_t)(3.5f + (c - 4.5f) * slope + 0.5f);
      if (r >= 0 && r < 8) fb[r][c] = 7;
    }
  }
}

// 12. Perimeter Shield (Traces 32 edge LEDs clockwise, then fires a horizontal scan wave inside)
void mode12_PerimeterShield(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  if (reset) { lastT = millis(); step = 0; clearFB(); }
  if (millis() - lastT >= 40) {
    lastT = millis();
    step = (step + 1) % 48;
    clearFB();
    uint8_t perimTotal = 2 * NUM_COLS + 12;

    if (step < perimTotal) {
      for (uint8_t i = 0; i <= step; i++) plotPerimeterPixel(i);
    } else {
      for (uint8_t i = 0; i < perimTotal; i++) plotPerimeterPixel(i);
      uint8_t scanRow = (step - perimTotal);
      if (scanRow >= 1 && scanRow <= 6) {
        for (uint8_t c = 1; c < NUM_COLS - 1; c++) fb[scanRow][c] = 7;
      }
    }
  }
}

// 13. Binary Data Stream (Two 4-col blocks flipping bits separated by pulsing center divider)
void mode13_BinaryDataStream(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t dividerTick = 0;
  if (reset) { lastT = millis(); dividerTick = 0; clearFB(); }
  if (millis() - lastT >= 50) {
    lastT = millis();
    dividerTick++;
    uint8_t cMid1 = NUM_COLS / 2 - 1, cMid2 = NUM_COLS / 2;

    for (int8_t r = 7; r > 0; r--) {
      for (uint8_t c = 0; c < cMid1; c++) fb[r][c] = fb[r - 1][c];
      for (uint8_t c = cMid2 + 1; c < NUM_COLS; c++) fb[r][c] = fb[r - 1][c];
    }
    for (uint8_t c = 0; c < cMid1; c++) fb[0][c] = (random(0, 10) > 4) ? 7 : 0;
    for (uint8_t c = cMid2 + 1; c < NUM_COLS; c++) fb[0][c] = (random(0, 10) > 4) ? 7 : 0;

    bool divOn = (dividerTick / 4) % 2 == 0;
    for (uint8_t r = 0; r < 8; r++) {
      fb[r][cMid1] = (divOn && (r % 2 == 0)) ? 7 : 0;
      fb[r][cMid2] = (divOn && (r % 2 == 1)) ? 7 : 0;
    }
  }
}

// 14. Pinwheel Turbine (Four 4-pixel blades anchored at center rotating clockwise through 8 steps)
void mode14_PinwheelTurbine(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t angleStep = 0;
  if (reset) { lastT = millis(); angleStep = 0; clearFB(); }
  if (millis() - lastT >= 60) {
    lastT = millis();
    angleStep = (angleStep + 1) % 8;
    clearFB();
    float a = angleStep * (3.14159f / 4.0f);
    float cx = (NUM_COLS - 1) / 2.0f;
    float cy = 3.5f;

    for (uint8_t blade = 0; blade < 4; blade++) {
      float ba = a + blade * (3.14159f / 2.0f);
      float cosA = cos(ba), sinA = sin(ba);
      for (uint8_t d = 1; d <= 4; d++) {
        int8_t c = (int8_t)(cx + d * cosA + 0.5f);
        int8_t r = (int8_t)(cy + d * sinA + 0.5f);
        if (r >= 0 && r < 8 && c >= 0 && c < NUM_COLS) fb[r][c] = 7;
      }
    }
  }
}

// 15. Autonomous Pong (Two 3-pixel vertical paddles on cols 0 & 9 rallying a 1-pixel ball)
void mode15_AutonomousPong(bool reset) {
  static uint32_t lastT = 0;
  static int8_t bx = 1, by = 3;
  static int8_t vx = 1, vy = 1;
  static int8_t pL = 2, pR = 2;
  if (reset) {
    lastT = millis(); bx = 1; by = 3; vx = 1; vy = 1; pL = 2; pR = 2; clearFB();
  }
  if (millis() - lastT >= 55) {
    lastT = millis();
    clearFB();
    bx += vx;
    by += vy;
    if (by <= 0) { by = 0; vy = 1; }
    else if (by >= 7) { by = 7; vy = -1; }

    if (by < pL + 1 && pL > 0) pL--;
    else if (by > pL + 1 && pL < 5) pL++;

    if (by < pR + 1 && pR > 0) pR--;
    else if (by > pR + 1 && pR < 5) pR++;

    if (bx <= 1) { bx = 1; vx = 1; }
    else if (bx >= NUM_COLS - 2) { bx = NUM_COLS - 2; vx = -1; }

    for (uint8_t i = 0; i < 3; i++) {
      if (pL + i < 8) fb[pL + i][0] = 7;
      if (pR + i < 8) fb[pR + i][NUM_COLS - 1] = 7;
    }
    fb[by][bx] = 7;
  }
}

// 16. Marching Chevrons (Nested right-pointing chevrons marching from col 0 to col 9)
void mode16_MarchingChevrons(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t offset = 0;
  if (reset) { lastT = millis(); offset = 0; clearFB(); }
  if (millis() - lastT >= 50) {
    lastT = millis();
    offset = (offset + 1) % 4;
    clearFB();
    for (int8_t tip = -4 + offset; tip < NUM_COLS + 4; tip += 4) {
      for (int8_t i = 0; i < 4; i++) {
        int8_t c = tip - i;
        if (c >= 0 && c < NUM_COLS) {
          fb[3 - i][c] = 7;
          fb[4 + i][c] = 7;
        }
      }
    }
  }
}

// 17. Checkerboard Flip (Alternates between odd & even checkerboards with 1-frame blank transition)
void mode17_CheckerboardFlip(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t state = 0;
  if (reset) { lastT = millis(); state = 0; clearFB(); }
  uint16_t dur = (state == 1 || state == 3) ? 40 : 250;
  if (millis() - lastT >= dur) {
    lastT = millis();
    state = (state + 1) % 4;
    clearFB();
    if (state == 0) {
      for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          if ((r + c) % 2 == 0) fb[r][c] = 7;
        }
      }
    } else if (state == 2) {
      for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          if ((r + c) % 2 == 1) fb[r][c] = 7;
        }
      }
    }
  }
}

// 18. Chasing Spiral (Short 5-pixel segment spiraling inward clockwise to core and back out)
const uint8_t SPIRAL_PATH[52][2] PROGMEM = {
  {0,0},{0,1},{0,2},{0,3},{0,4},{0,5},{0,6},{0,7},{0,8},{0,9},
  {1,9},{2,9},{3,9},{4,9},{5,9},{6,9},{7,9},
  {7,8},{7,7},{7,6},{7,5},{7,4},{7,3},{7,2},{7,1},{7,0},
  {6,0},{5,0},{4,0},{3,0},{2,0},{1,0},
  {1,1},{1,2},{1,3},{1,4},{1,5},{1,6},{1,7},{1,8},
  {2,8},{3,8},{4,8},{5,8},{6,8},
  {6,7},{6,6},{6,5},{6,4},{6,3},{6,2},{6,1}
};

void mode18_ChasingSpiral(bool reset) {
  static uint32_t lastT = 0;
  static int8_t head = 0;
  static int8_t dir = 1;
  if (reset) { lastT = millis(); head = 0; dir = 1; clearFB(); }
  if (millis() - lastT >= 35) {
    lastT = millis();
    clearFB();
    head += dir;
    if (head >= 51) { head = 51; dir = -1; }
    else if (head <= 0) { head = 0; dir = 1; }

    for (int8_t i = 0; i < 5; i++) {
      int8_t idx = head - (dir * i);
      if (idx >= 0 && idx < 52) {
        uint8_t r = pgm_read_byte(&SPIRAL_PATH[idx][0]);
        uint8_t c = pgm_read_byte(&SPIRAL_PATH[idx][1]);
        if (NUM_COLS == 8 && c >= 8) c = 7;
        if (r < 8 && c < NUM_COLS) fb[r][c] = 7;
      }
    }
  }
}

// 19. Pacman Chomp (Circular Pacman opening/closing wedge mouth traveling L-to-R eating dots)
void mode19_PacmanChomp(bool reset) {
  static uint32_t lastT = 0;
  static int8_t x = -6;
  static bool mouthOpen = false;
  if (reset) { lastT = millis(); x = -6; mouthOpen = false; clearFB(); }
  if (millis() - lastT >= 80) {
    lastT = millis();
    clearFB();
    x++;
    if (x > NUM_COLS + 2) x = -6;
    mouthOpen = !mouthOpen;

    for (int8_t d = 0; d < NUM_COLS; d += 2) {
      if (d > x + 3) fb[4][d] = 7;
    }

    for (int8_t r = 0; r < 6; r++) {
      for (int8_t c = 0; c < 6; c++) {
        int8_t px = x + c, py = 1 + r;
        if (px >= 0 && px < NUM_COLS && py >= 0 && py < 8) {
          bool inCircle = (r == 0 && c >= 1 && c <= 4) ||
                          (r == 5 && c >= 1 && c <= 4) ||
                          (r >= 1 && r <= 4);
          bool inMouth = mouthOpen && (
            (c >= 3 && (r == 2 || r == 3)) ||
            (c >= 4 && (r == 1 || r == 4))
          );
          if (inCircle && !inMouth) fb[py][px] = 7;
        }
      }
    }
  }
}

// 20. Asteroid Dodge (3-pixel V-shaped ship on col 1 dodging 2x2 asteroid blocks flying from col 9)
void mode20_AsteroidDodge(bool reset) {
  static uint32_t lastT = 0;
  static int8_t shipY = 3;
  static int8_t astX = NUM_COLS;
  static int8_t astY = 2;
  if (reset) {
    lastT = millis(); shipY = 3; astX = NUM_COLS; astY = 2; clearFB();
  }
  if (millis() - lastT >= 55) {
    lastT = millis();
    clearFB();
    astX--;
    if (astX < -2) {
      astX = NUM_COLS;
      astY = random(0, 6);
    }
    if (astX <= 5) {
      if (astY <= 3 && shipY < 5) shipY++;
      else if (astY > 3 && shipY > 2) shipY--;
    }

    fb[shipY][1] = 7;
    if (shipY > 0) fb[shipY - 1][0] = 7;
    if (shipY < 7) fb[shipY + 1][0] = 7;

    for (int8_t dr = 0; dr < 2; dr++) {
      for (int8_t dc = 0; dc < 2; dc++) {
        int8_t r = astY + dr;
        int8_t c = astX + dc;
        if (r >= 0 && r < 8 && c >= 0 && c < NUM_COLS) fb[r][c] = 7;
      }
    }
  }
}

// 21. Campfire Flame (Organic licking flames with natural wind sway and rising embers)
void mode21_CampfireFlame(bool reset) {
  static uint32_t lastT = 0;
  static float sway = 0;
  static int8_t flameH[NUM_COLS];
  static int8_t targetH[NUM_COLS];
  static int8_t sparkX[3];
  static int8_t sparkY[3];

  if (reset) {
    lastT = millis(); sway = 0;
    for (uint8_t c = 0; c < NUM_COLS; c++) { flameH[c] = 2; targetH[c] = 3; }
    for (uint8_t i = 0; i < 3; i++) { sparkY[i] = -1; sparkX[i] = 4; }
    clearFB();
  }

  if (millis() - lastT >= 40) {
    lastT = millis();
    sway += 0.09f;
    clearFB();

    float wind = sin(sway) * 1.1f;
    float center = (NUM_COLS - 1) / 2.0f + wind;

    // Pick new target heights with natural tapered bell curve
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      float dist = abs(c - center);
      if (dist < 3.8f) {
        int8_t maxH = (int8_t)(7.8f - dist * 1.5f + random(-1, 2));
        maxH = constrain(maxH, 2, 8);
        targetH[c] = random(maxH - 2, maxH + 1);
      } else {
        targetH[c] = 0;
      }

      // Smoothly chase target height
      if (flameH[c] < targetH[c]) flameH[c]++;
      else if (flameH[c] > targetH[c]) flameH[c]--;

      // Render flame column from bottom (row 7) upwards
      for (int8_t h = 0; h < flameH[c]; h++) {
        int8_t r = 7 - h;
        if (r >= 0 && r < 8) fb[r][c] = 7;
      }
    }

    // Glowing log/ember bed at bottom center
    int8_t logLeft = (int8_t)(center - 1.5f);
    int8_t logRight = (int8_t)(center + 1.5f);
    for (int8_t c = logLeft; c <= logRight; c++) {
      if (c >= 0 && c < NUM_COLS) {
        fb[7][c] = 7;
        fb[6][c] = 7;
      }
    }

    // Rising sparks that detach and drift away with the wind
    for (uint8_t i = 0; i < 3; i++) {
      if (sparkY[i] < 0) {
        if (random(0, 4) == 0) {
          int8_t sc = (int8_t)(center + random(-1, 2) + 0.5f);
          sc = constrain(sc, 0, NUM_COLS - 1);
          sparkY[i] = 7 - flameH[sc];
          sparkX[i] = sc;
        }
      } else {
        sparkY[i]--; // Float upward
        if (wind > 0.3f && random(0, 2) == 0) sparkX[i]++;
        else if (wind < -0.3f && random(0, 2) == 0) sparkX[i]--;

        if (sparkY[i] >= 0 && sparkY[i] < 8 && sparkX[i] >= 0 && sparkX[i] < NUM_COLS) {
          fb[sparkY[i]][sparkX[i]] = 7;
        }
      }
    }
  }
}

// 22. Vertical Raindrops (Staggered single-pixel raindrops falling cleanly from row 0 to 7)
void mode22_VerticalRaindrops(bool reset) {
  static uint32_t lastT = 0;
  static int8_t dropY[NUM_COLS];
  if (reset) {
    lastT = millis();
    for (uint8_t c = 0; c < NUM_COLS; c++) dropY[c] = -random(1, 10);
    clearFB();
  }
  if (millis() - lastT >= 45) {
    lastT = millis();
    clearFB();
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      dropY[c]++;
      if (dropY[c] >= 8) {
        dropY[c] = -random(2, 8);
      }
      if (dropY[c] >= 0 && dropY[c] < 8) {
        fb[dropY[c]][c] = 7;
      }
    }
  }
}

// 23. Puddle Ripples (Concentric expanding diamond ripple rings spawning & dissipating)
void mode23_PuddleRipples(bool reset) {
  static uint32_t lastT = 0;
  static int8_t r0 = 4, c0 = 5, rad = 0;
  if (reset) { lastT = millis(); r0 = 4; c0 = 5; rad = 0; clearFB(); }
  if (millis() - lastT >= 60) {
    lastT = millis();
    clearFB();
    rad++;
    if (rad > 5) {
      rad = 0;
      r0 = random(2, 6);
      c0 = random(2, NUM_COLS - 2);
    }
    for (int8_t r = 0; r < 8; r++) {
      for (int8_t c = 0; c < NUM_COLS; c++) {
        int8_t dist = abs(r - r0) + abs(c - c0);
        if (dist == rad) fb[r][c] = 7;
      }
    }
  }
}

// 24. Ocean Wave (Rising diagonal crest curling at row 1 and crashing flat across rows 6-7)
void mode24_OceanWave(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t stage = 0;
  if (reset) { lastT = millis(); stage = 0; clearFB(); }
  if (millis() - lastT >= 55) {
    lastT = millis();
    stage = (stage + 1) % 18;
    clearFB();

    if (stage <= 8) {
      for (uint8_t c = 0; c < NUM_COLS; c++) {
        int8_t h = (stage * (c + 1)) / NUM_COLS;
        int8_t rTop = 7 - h;
        if (rTop < 1) rTop = 1;
        for (int8_t r = rTop; r < 8; r++) fb[r][c] = 7;
      }
      if (stage >= 6) {
        fb[1][NUM_COLS - 2] = 7;
        fb[2][NUM_COLS - 1] = 7;
      }
    } else if (stage <= 12) {
      for (uint8_t c = 0; c < NUM_COLS; c++) {
        fb[6][c] = 7;
        fb[7][c] = 7;
        if (stage == 9 || stage == 10) {
          if (c % 2 == (stage % 2)) fb[5][c] = 7;
        }
      }
    } else {
      for (uint8_t c = 0; c < NUM_COLS; c++) {
        if ((c + stage) % 2 == 0) fb[7][c] = 7;
      }
    }
  }
}

// 25. Newton's Cradle (5 pendulums across 10 cols; left ball swings, strikes center 3, launches right)
void mode25_NewtonsCradle(bool reset) {
  static uint32_t lastT = 0;
  static uint8_t step = 0;
  if (reset) { lastT = millis(); step = 0; clearFB(); }
  if (millis() - lastT >= 50) {
    lastT = millis();
    step = (step + 1) % 12;
    clearFB();

    for (uint8_t i = 1; i <= 3; i++) {
      uint8_t c = 1 + i * 2;
      if (c < NUM_COLS) {
        fb[0][c] = 7;
        fb[6][c] = 7;
      }
    }

    int8_t leftBallR = 6, leftBallC = 1;
    int8_t rightBallR = 6, rightBallC = (NUM_COLS > 8 ? 9 : 7);

    if (step == 0) { leftBallR = 2; leftBallC = 0; }
    else if (step == 1) { leftBallR = 4; leftBallC = 0; }
    else if (step == 2) { leftBallR = 6; leftBallC = 1; }
    else if (step == 3) { rightBallR = 4; rightBallC = (NUM_COLS > 8 ? 9 : 7); }
    else if (step == 4 || step == 5) { rightBallR = 2; rightBallC = (NUM_COLS > 8 ? 9 : 7); }
    else if (step == 6) { rightBallR = 4; rightBallC = (NUM_COLS > 8 ? 9 : 7); }
    else if (step == 7) { rightBallR = 6; rightBallC = (NUM_COLS > 8 ? 9 : 7); }
    else if (step == 8) { leftBallR = 4; leftBallC = 0; }
    else if (step == 9 || step == 10) { leftBallR = 2; leftBallC = 0; }
    else if (step == 11) { leftBallR = 4; leftBallC = 0; }

    if (leftBallC >= 0 && leftBallC < NUM_COLS) {
      fb[0][1] = 7;
      for (int8_t r = 1; r < leftBallR; r++) fb[r][(r * leftBallC) / leftBallR] = 7;
      fb[leftBallR][leftBallC] = 7;
    }
    if (rightBallC >= 0 && rightBallC < NUM_COLS) {
      uint8_t pC = (NUM_COLS > 8 ? 9 : 7);
      fb[0][pC] = 7;
      for (int8_t r = 1; r < rightBallR; r++) fb[r][rightBallC] = 7;
      fb[rightBallR][rightBallC] = 7;
    }
  }
}

// 26. Breathing Box (Hollow square expanding from 2x2 to 8x8, holding briefly, contracting)
void mode26_BreathingBox(bool reset) {
  static uint32_t lastT = 0;
  static int8_t size = 0;
  static int8_t dir = 1;
  static uint8_t hold = 0;
  if (reset) { lastT = millis(); size = 0; dir = 1; hold = 0; clearFB(); }
  if (millis() - lastT >= 60) {
    lastT = millis();
    if (hold > 0) {
      hold--;
      return;
    }
    size += dir;
    if (size >= 3) {
      size = 3; dir = -1; hold = 3;
    } else if (size <= 0) {
      size = 0; dir = 1; hold = 3;
    }
    clearFB();
    uint8_t c1 = NUM_COLS / 2 - 1, c2 = NUM_COLS / 2;
    int8_t rTop = 3 - size, rBot = 4 + size;
    int8_t cLeft = c1 - size, cRight = c2 + size;

    for (int8_t c = cLeft; c <= cRight; c++) {
      if (c >= 0 && c < NUM_COLS) {
        if (rTop >= 0 && rTop < 8) fb[rTop][c] = 7;
        if (rBot >= 0 && rBot < 8) fb[rBot][c] = 7;
      }
    }
    for (int8_t r = rTop; r <= rBot; r++) {
      if (r >= 0 && r < 8) {
        if (cLeft >= 0 && cLeft < NUM_COLS) fb[r][cLeft] = 7;
        if (cRight >= 0 && cRight < NUM_COLS) fb[r][cRight] = 7;
      }
    }
  }
}

// 27. Fireworks Burst (Rocket launches from row 7 to row 2, bursts into 8 radial spark trails)
void mode27_FireworksBurst(bool reset) {
  static uint32_t lastT = 0;
  static int8_t stage = 0;
  static int8_t bx = NUM_COLS / 2;
  if (reset) { lastT = millis(); stage = 0; bx = NUM_COLS / 2; clearFB(); }
  if (millis() - lastT >= 50) {
    lastT = millis();
    clearFB();
    stage++;
    if (stage <= 5) {
      fb[7 - stage][bx] = 7;
    } else if (stage == 6) {
      for (int8_t dr = -1; dr <= 1; dr++) {
        for (int8_t dc = -1; dc <= 1; dc++) {
          int8_t r = 2 + dr, c = bx + dc;
          if (r >= 0 && r < 8 && c >= 0 && c < NUM_COLS) fb[r][c] = 7;
        }
      }
    } else if (stage == 7) {
      for (int8_t dr = -2; dr <= 2; dr++) {
        for (int8_t dc = -2; dc <= 2; dc++) {
          if (abs(dr) == 2 || abs(dc) == 2) {
            int8_t r = 2 + dr, c = bx + dc;
            if (r >= 0 && r < 8 && c >= 0 && c < NUM_COLS) fb[r][c] = 7;
          }
        }
      }
    } else if (stage == 8) {
      for (int8_t dr = -1; dr <= 3; dr++) {
        for (int8_t dc = -2; dc <= 2; dc++) {
          if (abs(dr - 1) == 2 || abs(dc) == 2) {
            int8_t r = 2 + dr, c = bx + dc;
            if (r >= 0 && r < 8 && c >= 0 && c < NUM_COLS) fb[r][c] = 7;
          }
        }
      }
    } else {
      stage = 0;
      bx = random(2, NUM_COLS - 2);
    }
  }
}

// 28. Waving Flag (10x5 flag block rippling continuously in horizontal wave across cols 0-9)
void mode28_WavingFlag(bool reset) {
  static uint32_t lastT = 0;
  static float phase = 0;
  if (reset) { lastT = millis(); phase = 0; clearFB(); }
  if (millis() - lastT >= 45) {
    lastT = millis();
    phase += 0.35f;
    clearFB();
    for (uint8_t r = 1; r < 8; r++) fb[r][0] = 7; // Flag pole

    for (uint8_t c = 1; c < NUM_COLS; c++) {
      int8_t rTop = (int8_t)(1.5f + sin(c * 0.75f - phase) * 1.2f + 0.5f);
      rTop = constrain(rTop, 0, 3);
      for (uint8_t h = 0; h < 5; h++) {
        int8_t r = rTop + h;
        if (r >= 0 && r < 8) fb[r][c] = 7;
      }
    }
  }
}

// Conway's Game of Life (Toroidal wrap-around, PWM fade, 8-hash endless play, gliders/reseed)
void runGameOfLife(bool reset, TouchEvent ev) {
  static uint8_t currentGrid[8][NUM_COLS];
  static uint8_t nextGrid[8][NUM_COLS];
  static uint16_t history[8];
  static uint8_t histIdx = 0;
  static uint32_t lastGenTime = 0;
  static uint8_t subFrame = 0; // 0, 1, 2 (3 PWM fade frames per 200ms generation)
  static bool isPaused = false;
  static uint32_t pauseStart = 0;

  if (reset) {
    // Start with a random fill at about 30% density
    for (uint8_t r = 0; r < 8; r++) {
      for (uint8_t c = 0; c < NUM_COLS; c++) {
        currentGrid[r][c] = (random(0, 100) < 30) ? 1 : 0;
        nextGrid[r][c] = 0;
      }
    }
    for (uint8_t i = 0; i < 8; i++) history[i] = 0;
    histIdx = 0;
    subFrame = 0;
    isPaused = false;
    lastGenTime = millis();
    clearFB();
    return;
  }

  // Helper lambda for glider/reseed injection
  auto injectLife = [&]() {
    if (random(0, 2) == 0) {
      for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < NUM_COLS; c++) currentGrid[r][c] = (random(0, 100) < 30) ? 1 : 0;
      }
    } else {
      uint8_t gr = random(0, 8), gc = random(0, NUM_COLS), orient = random(0, 4);
      const int8_t gliders[4][5][2] PROGMEM = {
        { {0,1}, {1,2}, {2,0}, {2,1}, {2,2} },
        { {0,0}, {0,2}, {1,1}, {1,2}, {2,1} },
        { {0,0}, {0,1}, {0,2}, {1,0}, {2,1} },
        { {0,1}, {1,0}, {1,1}, {2,0}, {2,2} }
      };
      for (uint8_t i = 0; i < 5; i++) {
        int8_t dr = (int8_t)pgm_read_byte(&gliders[orient][i][0]);
        int8_t dc = (int8_t)pgm_read_byte(&gliders[orient][i][1]);
        currentGrid[(gr + dr + 8) % 8][(gc + dc + NUM_COLS) % NUM_COLS] = 1;
      }
    }
    for (uint8_t i = 0; i < 8; i++) history[i] = 0;
  };

  // Single tap while in Game of Life triggers instant reseed or glider
  if (ev == EV_SINGLE_TAP) {
    injectLife();
    isPaused = false;
    subFrame = 0;
  }

  uint32_t now = millis();

  if (isPaused) {
    // Wait about 2 seconds so the stagnant pattern is visible
    if (now - pauseStart >= 2000) {
      isPaused = false;
      lastGenTime = now;
      subFrame = 0;
      injectLife();
    }
    return;
  }

  // 1 generation every 200ms, split into 3 PWM sub-frame steps (~66ms each)
  if (now - lastGenTime >= 66) {
    lastGenTime = now;

    if (subFrame == 0) {
      // Step 1: Compute Conway's rules on full 8 x NUM_COLS toroidal grid
      const int8_t dr[] = {-1, -1, -1, 0, 0, 1, 1, 1};
      const int8_t dc[] = {-1, 0, 1, -1, 1, -1, 0, 1};

      uint8_t pop = 0;
      uint16_t curHash = 0x811C;

      for (uint8_t r = 0; r < 8; r++) {
        uint16_t rowBits = 0;
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          uint8_t neighbors = 0;
          for (uint8_t i = 0; i < 8; i++) {
            uint8_t nr = (r + dr[i] + 8) % 8;
            uint8_t nc = (c + dc[i] + NUM_COLS) % NUM_COLS;
            if (currentGrid[nr][nc]) neighbors++;
          }

          if (currentGrid[r][c]) {
            pop++;
            rowBits |= (1 << c);
            nextGrid[r][c] = (neighbors == 2 || neighbors == 3) ? 1 : 0;
          } else {
            nextGrid[r][c] = (neighbors == 3) ? 1 : 0;
          }
        }
        curHash ^= rowBits;
        curHash *= 0x0193;
      }

      // Check Endless Play stagnation rules:
      bool stagnant = (pop == 0);
      for (uint8_t i = 0; i < 8; i++) {
        if (history[i] == curHash) { stagnant = true; break; }
      }

      // Record hash in ring buffer
      history[histIdx] = curHash;
      histIdx = (histIdx + 1) % 8;

      if (stagnant) {
        isPaused = true;
        pauseStart = now;
        for (uint8_t r = 0; r < 8; r++) {
          for (uint8_t c = 0; c < NUM_COLS; c++) fb[r][c] = currentGrid[r][c] ? 7 : 0;
        }
        return;
      }

      // PWM Frame 0: newborn ramps to 2, dying fades to 5, surviving stays 7
      for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          if (currentGrid[r][c] && nextGrid[r][c]) fb[r][c] = 7;
          else if (!currentGrid[r][c] && nextGrid[r][c]) fb[r][c] = 2; // Newborn frame 1
          else if (currentGrid[r][c] && !nextGrid[r][c]) fb[r][c] = 5; // Dying frame 1
          else fb[r][c] = 0;
        }
      }
      subFrame = 1;
    } else if (subFrame == 1) {
      // PWM Frame 1: newborn ramps to 5, dying fades to 2
      for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          if (currentGrid[r][c] && nextGrid[r][c]) fb[r][c] = 7;
          else if (!currentGrid[r][c] && nextGrid[r][c]) fb[r][c] = 5; // Newborn frame 2
          else if (currentGrid[r][c] && !nextGrid[r][c]) fb[r][c] = 2; // Dying frame 2
          else fb[r][c] = 0;
        }
      }
      subFrame = 2;
    } else if (subFrame == 2) {
      // PWM Frame 2: newborn reaches full 7, dying reaches 0
      for (uint8_t r = 0; r < 8; r++) {
        for (uint8_t c = 0; c < NUM_COLS; c++) {
          currentGrid[r][c] = nextGrid[r][c];
          fb[r][c] = currentGrid[r][c] ? 7 : 0;
        }
      }
      subFrame = 0; // Next generation ready
    }
  }
}

// =========================================================================================
// 16. ARDUINO SETUP & MAIN LOOP
// =========================================================================================
void setup() {
  initFastPins();

  // Initialize random seed from analog pin A7 noise + micros()
  randomSeed(analogRead(NOISE_PIN) + micros());
}

void loop() {
  // 1. High-Speed Non-Blocking Row Multiplexing with PWM (~625 Hz frame, ~89 Hz PWM)
  refreshDisplay();

  // 2. Non-blocking TTP223 touch sensor update
  TouchEvent ev = processTouch();

  // 1. Double tap toggles display sleep/wake
  if (ev == EV_DOUBLE_TAP) {
    isOff = !isOff;
    if (isOff) clearFB();
    else modeReset = true;
    return;
  }

  if (isOff) return;

  // 2. Triple Tap toggles Game of Life from ANY mode
  if (ev == EV_TRIPLE_TAP) {
    if (!inGameOfLife) {
      fillFB(7); // Brief feedback flash
      inGameOfLife = true;
      inSecretMode = false;
      inLightShow = false;
      inSecretsReel = false;
      previousMode = currentMode;
      modeReset = true;
      return;
    } else {
      inGameOfLife = false;
      currentMode = previousMode;
      modeReset = true;
      return;
    }
  }

  // 3. 5-Second Hold launches Secrets Reel immediately from ANY mode
  if (ev == EV_HOLD_5S) {
    fillFB(7); // Immediate feedback flash
    inSecretsReel = true;
    inSecretMode = false;
    inLightShow = false;
    inGameOfLife = false;
    inStartup = false;
    previousMode = currentMode;
    return;
  }

  // 4. Startup Animation Handler (Powers on once)
  if (inStartup) {
    runStartupAnimation(ev);
    return;
  }

  // 5. Secrets Reel Execution
  if (inSecretsReel) {
    runSecretsReel(ev);
    return;
  }

  // 6. Light Show Trigger (Release between 3.0s and 4.9s)
  if (ev == EV_REL_3S_5S && !inLightShow && !inGameOfLife) {
    fillFB(7); // Flash
    inLightShow = true;
    inSecretMode = false;
    previousMode = currentMode;
    return;
  }

  // 7. Secret Mode Trigger (Release between 1.0s and 2.9s)
  if (ev == EV_REL_1S_3S && !inSecretMode && !inLightShow && !inGameOfLife) {
    inSecretMode = true;
    previousMode = currentMode;
    clearFB();
    return;
  }

  // 8. Active Mode Delegations
  if (inGameOfLife) {
    if (ev == EV_REL_1S_3S || ev == EV_REL_3S_5S || ev == EV_HOLD_5S) {
      inGameOfLife = false;
      currentMode = previousMode;
      modeReset = true;
      return;
    }
    bool rst = modeReset;
    modeReset = false;
    runGameOfLife(rst, ev);
    return;
  }

  if (inLightShow) {
    runLightShow(ev);
    return;
  }

  if (inSecretMode) {
    runSecretMode(ev);
    return;
  }

  // 9. Normal Mode: Single Tap Advances Mode 1 -> 28 -> 1
  if (ev == EV_SINGLE_TAP) {
    currentMode++;
    if (currentMode > NUM_MODES) currentMode = 1;
    modeReset = true;
  }

  // 10. Dispatcher for 28 Standard Modes
  bool reset = modeReset;
  modeReset = false;

  switch (currentMode) {
    case 1:  mode1_BeatingHeart(reset);       break;
    case 2:  mode2_BrokenHeart(reset);        break;
    case 3:  mode3_HeartFillUp(reset);        break;
    case 4:  mode4_VoiceWaveform(reset);      break;
    case 5:  mode5_TelemetryECG(reset);       break;
    case 6:  mode6_RadarSweep(reset);         break;
    case 7:  mode7_LockOnReticle(reset);      break;
    case 8:  mode8_ParticleOrbit(reset);      break;
    case 9:  mode9_RepulsorCharge(reset);     break;
    case 10: mode10_DoubleHelixDNA(reset);    break;
    case 11: mode11_ArtificialHorizon(reset); break;
    case 12: mode12_PerimeterShield(reset);   break;
    case 13: mode13_BinaryDataStream(reset);  break;
    case 14: mode14_PinwheelTurbine(reset);   break;
    case 15: mode15_AutonomousPong(reset);    break;
    case 16: mode16_MarchingChevrons(reset);  break;
    case 17: mode17_CheckerboardFlip(reset);  break;
    case 18: mode18_ChasingSpiral(reset);     break;
    case 19: mode19_PacmanChomp(reset);       break;
    case 20: mode20_AsteroidDodge(reset);     break;
    case 21: mode21_CampfireFlame(reset);     break;
    case 22: mode22_VerticalRaindrops(reset); break;
    case 23: mode23_PuddleRipples(reset);     break;
    case 24: mode24_OceanWave(reset);         break;
    case 25: mode25_NewtonsCradle(reset);     break;
    case 26: mode26_BreathingBox(reset);      break;
    case 27: mode27_FireworksBurst(reset);    break;
    case 28: mode28_WavingFlag(reset);        break;
    default: currentMode = 1;                 break;
  }
}

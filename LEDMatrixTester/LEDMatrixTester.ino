/*
 * =========================================================================================
 * 8-ROW LED MATRIX HARDWARE DIAGNOSTIC & WIRING TESTER
 * Configurable Width: 8x8 or 8x10 Matrix
 * Microcontroller: Arduino Nano (ATmega328P, 16MHz, 5V)
 * =========================================================================================
 * 
 * Purpose:
 *   Scans every single LED one by one across all 8 rows and NUM_COLS columns.
 *   Prints the exact Row index, Column index, Arduino Pin names, and A6 Touch Sensor
 *   status over Serial (115200 baud).
 *
 * Hardware Configuration:
 *   Columns (ANODES):
 *     const byte COL_PINS[10] = {12, 11, 10, 9, 8, 6, 7, 5, 4, 3};
 *     When NUM_COLS is 8: uses D12, D11, D10, D9, D8, D6, D7, D5.
 *     When NUM_COLS is 10: additionally uses D4, D3.
 *     Active column: OUTPUT HIGH (+5V).
 *     Inactive columns: INPUT (High-Z, pullups disabled).
 *
 *   Rows (CATHODES, 330 ohm series resistors):
 *     Row 0: D2,  Row 1: A4,  Row 2: A5,  Row 3: A3,
 *     Row 4: A2,  Row 5: A1,  Row 6: A0,  Row 7: D13
 *     Active row: OUTPUT LOW (GND).
 *     Inactive rows: OUTPUT HIGH (+5V).
 *
 *   Touch Sensor:
 *     Analog pin A6.
 * =========================================================================================
 */

#include <Arduino.h>

#define NUM_COLS 10 // Set to 10 for 8x10 keychain (or 8 for 8x8 keychain)

const byte COL_PINS[10] = {12, 11, 10, 9, 8, 6, 7, 5, 4, 3};
const char* const COL_NAMES[10] = {"D12", "D11", "D10", "D9", "D8", "D6", "D7", "D5", "D4", "D3"};

const uint8_t ROW_PINS[8]  = {2, A4, A5, A3, A2, A1, A0, 13};
const char* const ROW_NAMES[8]  = {"D2", "A4", "A5", "A3", "A2", "A1", "A0", "D13"};
const uint8_t TOUCH_PIN    = A6; // Touch sensor on analog-only pin A6

// Scan speed: time spent on each LED in milliseconds
const uint16_t STEP_DELAY_MS = 200;

void blankMatrix() {
  // 1. Inactive columns must be INPUT High-Z (never driven LOW to prevent reverse bias)
  for (uint8_t c = 0; c < NUM_COLS; c++) {
    pinMode(COL_PINS[c], INPUT);
    digitalWrite(COL_PINS[c], LOW); // Ensure internal pull-up is OFF
  }
  // 2. All row cathodes to HIGH (5V, so 0V across LED when anode is HIGH)
  for (uint8_t r = 0; r < 8; r++) {
    pinMode(ROW_PINS[r], OUTPUT);
    digitalWrite(ROW_PINS[r], HIGH);
  }
}

void lightSingleLED(uint8_t r, uint8_t c) {
  blankMatrix();

  // Set the specific row cathode to LOW (Sink current)
  digitalWrite(ROW_PINS[r], LOW);

  // Set the specific column anode to OUTPUT HIGH (Source current)
  pinMode(COL_PINS[c], OUTPUT);
  digitalWrite(COL_PINS[c], HIGH);
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000);

  Serial.println(F("\n========================================================"));
  Serial.print(F("   8x"));
  Serial.print(NUM_COLS);
  Serial.println(F(" LED MATRIX HARDWARE DIAGNOSTIC TEST BENCH"));
  Serial.println(F("========================================================"));
  Serial.print(F("Scanning LEDs sequentially across 8 rows and "));
  Serial.print(NUM_COLS);
  Serial.println(F(" columns..."));
  Serial.println(F("Checking polarity: Col = Anode (+5V), Row = Cathode (GND via 330R)"));
  Serial.println(F("Touch Sensor Pin: Analog Pin A6 (threshold: analogRead > 512)\n"));

  blankMatrix();
  delay(1000);
}

void loop() {
  for (uint8_t r = 0; r < 8; r++) {
    for (uint8_t c = 0; c < NUM_COLS; c++) {
      // Light up only this single pixel
      lightSingleLED(r, c);

      // Read touch sensor state on A6
      int touchVal = analogRead(TOUCH_PIN);
      bool isTouched = (touchVal > 512);

      // Print status to Serial Monitor
      Serial.print(F("LED #"));
      uint8_t ledNumber = (r * NUM_COLS) + c + 1;
      if (ledNumber < 10) Serial.print(' ');
      Serial.print(ledNumber);
      Serial.print(F("/"));
      Serial.print(8 * NUM_COLS);
      Serial.print(F(" -> [Row "));
      Serial.print(r);
      Serial.print(F(" ("));
      Serial.print(ROW_NAMES[r]);
      Serial.print(F("), Col "));
      Serial.print(c);
      Serial.print(F(" ("));
      Serial.print(COL_NAMES[c]);
      Serial.print(F(")] | Touch A6: "));
      Serial.print(touchVal);
      if (isTouched) {
        Serial.print(F(" [TOUCH DETECTED!]"));
      }
      Serial.println();

      delay(STEP_DELAY_MS);
    }
  }

  blankMatrix();
  Serial.println(F("\n--- Complete scan finished. Restarting in 1s ---\n"));
  delay(1000);
}

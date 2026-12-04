#include <Arduino.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

// ESP32 DevKit (classic ESP32). Stepper driver: A4988 / DRV8825 (STEP, DIR, ENABLE).
const byte STEP_PIN = 22;
const byte DIR_PIN = 23;
const byte ENABLE_PIN = 27;  // Active LOW on A4988 / DRV8825.
const unsigned long STEP_HALF_PERIOD_US = 2000;
const long MAX_TEST_STEPS = 10000;

char line[48];
byte lineLength = 0;
bool discardLine = false;
long stepsRemaining = 0;
bool stepHigh = false;
unsigned long lastEdgeUs = 0;

void stopStepper() {
  stepsRemaining = 0;
  stepHigh = false;
  digitalWrite(STEP_PIN, LOW);
  digitalWrite(ENABLE_PIN, HIGH);
}

void help() {
  Serial.println(F("m <-10000..10000> : relative steps (example: m 200)"));
  Serial.println(F("x : stop stepper"));
  Serial.println(F("h : help"));
}

void handleCommand(char *command) {
  if (strcmp(command, "x") == 0) {
    stopStepper();
    Serial.println(F("Stepper stopped."));
    return;
  }
  if (strcmp(command, "h") == 0) {
    help();
    return;
  }
  if (command[0] != 'm' || command[1] != ' ') {
    Serial.println(F("Invalid command. Send h for help."));
    return;
  }
  char *end;
  errno = 0;
  long value = strtol(command + 2, &end, 10);
  if (errno == ERANGE || end == command + 2 || *end != '\0') {
    Serial.println(F("Expected an integer."));
    return;
  }
  if (value < -MAX_TEST_STEPS || value > MAX_TEST_STEPS) {
    Serial.println(F("Too many steps."));
    return;
  }
  stopStepper();
  if (value != 0) {
    digitalWrite(DIR_PIN, value > 0 ? HIGH : LOW);
    stepsRemaining = value > 0 ? value : -value;
    digitalWrite(ENABLE_PIN, LOW);
    lastEdgeUs = micros();
  }
  Serial.println(F("Stepper command accepted."));
}

void setup() {
  // Preload the inactive level before switching ENABLE to output.
  digitalWrite(ENABLE_PIN, HIGH);
  pinMode(ENABLE_PIN, OUTPUT);
  pinMode(STEP_PIN, OUTPUT);
  pinMode(DIR_PIN, OUTPUT);
  stopStepper();
  Serial.begin(115200);
  Serial.println(F("ESP32 STEP/DIR test ready. No automatic movement."));
  help();
}

void loop() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (discardLine) {
        Serial.println(F("Command too long."));
      } else if (lineLength > 0) {
        line[lineLength] = '\0';
        handleCommand(line);
      }
      lineLength = 0;
      discardLine = false;
    } else if (!discardLine) {
      if (lineLength < sizeof(line) - 1) line[lineLength++] = c;
      else discardLine = true;
    }
  }

  // Non-blocking pulses keep the stop command responsive during a move.
  if (stepsRemaining > 0 && micros() - lastEdgeUs >= STEP_HALF_PERIOD_US) {
    lastEdgeUs = micros();
    stepHigh = !stepHigh;
    digitalWrite(STEP_PIN, stepHigh ? HIGH : LOW);
    if (!stepHigh && --stepsRemaining == 0) {
      stopStepper();
      Serial.println(F("Stepper move complete; driver disabled."));
    }
  }
}


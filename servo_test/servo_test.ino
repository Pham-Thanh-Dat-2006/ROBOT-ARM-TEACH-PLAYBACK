#include <Arduino.h>
#include <ESP32Servo.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

// Default pins for classic ESP32 DevKit; change for other ESP32 variants.
const byte SERVO_PIN = 18;
const int SERVO_MIN_DEG = 30;
const int SERVO_MAX_DEG = 150;
// Calibrate these pulse widths for your servo.
const int SERVO_MIN_US = 1000;
const int SERVO_MAX_US = 2000;

Servo servo;
char line[48];
byte lineLength = 0;
bool discardLine = false;

void help() {
  Serial.println(F("s <30..150> : servo angle (example: s 90)"));
  Serial.println(F("x : detach servo (release holding torque)"));
  Serial.println(F("h : help"));
}

void handleCommand(char *command) {
  if (strcmp(command, "x") == 0) {
    servo.detach();
    Serial.println(F("Servo detached."));
    return;
  }
  if (strcmp(command, "h") == 0) {
    help();
    return;
  }
  if (command[0] != 's' || command[1] != ' ') {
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
  if (value < SERVO_MIN_DEG || value > SERVO_MAX_DEG) {
    Serial.println(F("Servo angle outside configured limits."));
    return;
  }
  if (!servo.attached()) {
    servo.attach(SERVO_PIN, SERVO_MIN_US, SERVO_MAX_US);
    if (!servo.attached()) {
      Serial.println(F("Cannot attach servo. Check pin and PWM resources."));
      return;
    }
  }
  servo.write((int)value);
  Serial.println(F("Servo command sent."));
}

void setup() {
  Serial.begin(115200);
  servo.setPeriodHertz(50);
  Serial.println(F("ESP32 servo test ready. Send s 90 to start."));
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

}

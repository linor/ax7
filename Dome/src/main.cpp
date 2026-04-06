#include <Arduino.h>

#define ROTARY_A 5
#define ROTARY_B 6

#define MOTOR_DIR 9
#define MOTOR_PWM 10

#define HALL_SENSOR 3

void setup() {
  Serial.begin(9600);

  pinMode(HALL_SENSOR, INPUT);
  pinMode(ROTARY_A, INPUT);
  pinMode(ROTARY_B, INPUT);

  pinMode(MOTOR_DIR, OUTPUT);
  pinMode(MOTOR_PWM, OUTPUT);

  digitalWrite(MOTOR_DIR, 0);
}

int dir = 1;
int motorSpeed = 0;

int previousA = 0;
int previousB = 0;

void loop() {
  int a = digitalRead(ROTARY_A);
  int b = digitalRead(ROTARY_B);
  if (a != previousA) {
    if (digitalRead(ROTARY_A) == 0) {
      Serial.print("A");
    }
    previousA = a;
  }
  if (b != previousB) {
    if (digitalRead(ROTARY_B) == 0) {
      Serial.print("B");
    }
    previousB = b;
  }
/*
  motorSpeed = motorSpeed + dir;
  if (motorSpeed > 255) {
    motorSpeed = 255;
    dir = -1;
  } else if (motorSpeed <= 0) {
    motorSpeed = 0;
    dir = 1;
  }

  Serial.println(motorSpeed);
  analogWrite(MOTOR_PWM, 128); */
  // delay(50);
  
  // Serial.print(digitalRead(3)); Serial.print(digitalRead(ROTARY_A)); Serial.print(digitalRead(ROTARY_B));
  // Serial.println();
  // delay(10);
  //analogWrite(MOTOR_PWM, 80);
}


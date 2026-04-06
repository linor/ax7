#include <Arduino.h>
#include "../../Receiver/src/messages.h"
#include <FastLED.h>
#include <mcp2515.h>

#define NUM_LEDS 1
CRGB leds[NUM_LEDS];

struct can_frame canMsg;
MCP2515 mcp2515(4);


void setup() { 
  Serial.begin(9600);
  pinMode(A0, INPUT);

  FastLED.addLeds<APA106, 6>(leds, NUM_LEDS); 

  canMsg.can_id  = VoltageId;
  canMsg.can_dlc = 8;
  memset(&canMsg.data, 0, canMsg.can_dlc);

  mcp2515.reset();
  mcp2515.setBitrate(CAN_125KBPS, MCP_8MHZ);
  mcp2515.setNormalMode();

}

// 24V = 435.   446
// 27V = 490    503
// 12V = 216.   222
void loop() {
  int voltageReading = analogRead(A0);
  int voltage = map(voltageReading, 222, 446, 1200, 2400);

  int ledColor = max(0, min(255, voltage - 2380));

  Serial.print("Color: "); Serial.print(ledColor);
  Serial.print(" Voltage: "); Serial.print(voltage); 
  Serial.print(", analog: "); Serial.println(analogRead(A0));
  leds[0].r = 255 - ledColor;
  leds[0].g = ledColor;
  FastLED.show();

  auto *p = reinterpret_cast<BatteryVoltagePayload*>(canMsg.data);  
  p->voltageHigh= static_cast<uint8_t>(voltage >> 8);
  p->voltageLow = static_cast<uint8_t>(voltage & 0xFF);
  mcp2515.sendMessage(&canMsg);
  delay(500);
}

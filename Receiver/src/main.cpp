#include <Arduino.h>
#include <SPI.h>
#include <mcp2515.h>
#include <fport.h>
#include "messages.h"
#include <elapsedMillis.h>

struct can_frame canMsg;
struct can_frame receiveMsg;
MCP2515 mcp2515(4); // 8 voor oude/nieuwe servopcb // 4 voor fport can pcb

FPort fport;

elapsedMillis soundTimer;
uint16_t batteryVoltage;

uint32_t getBatteryVoltage(sensorType type) {
  switch(type) {
    case FSSP_DATAID_VFAS1: return batteryVoltage;
    default: return 0;
  }
}

void setup() {
  fport.begin(&Serial1);
  fport.addSensor(FSSP_DATAID_VFAS1, getBatteryVoltage);

  canMsg.can_id  = 0x0F6;
  canMsg.can_dlc = 8;
  memset(&canMsg.data, 0, canMsg.can_dlc);

  // while (!Serial);
  Serial.begin(115200);
  
  mcp2515.reset();
  mcp2515.setBitrate(CAN_125KBPS, MCP_8MHZ);
  mcp2515.setNormalMode();
}

unsigned int triStateToggle(int rcValue) {
  if (rcValue < 900) return 2;
  if (rcValue > 1000) return 0;
  return 1;
}

unsigned int twoStateToggle(int rcValue) {
  return rcValue > 1000;
}

uint8_t emotionCategory;
uint8_t soundTrigger;
uint8_t musicState;
uint8_t sireneState;
uint8_t rotationState;

void loop() {
  uint8_t newEmotionCategory = emotionCategory;
  uint8_t newSoundTrigger = soundTrigger;
  uint8_t newMusicState = musicState;
  uint8_t newSireneState = sireneState;
  uint8_t newRotationState = rotationState;

  uint8_t fportResult = fport.loop();
  switch (fportResult) {
    case RX_FRAME_COMPLETE:
      newEmotionCategory = triStateToggle(fport.channels[4]);
      newSoundTrigger = twoStateToggle(fport.channels[5]);
      newMusicState = triStateToggle(fport.channels[6]);
      newSireneState = triStateToggle(fport.channels[8]) > 0;
      newRotationState = twoStateToggle(fport.channels[7]);
      break;
  }

  bool soundChanged =
    (newEmotionCategory != emotionCategory) ||
    (newSoundTrigger != soundTrigger) ||
    (newMusicState != musicState) ||
    (newSireneState != sireneState);
  
  if (soundChanged || (soundTimer > 1000)) {
    // Serial.print("Emotion category: "); Serial.print(newEmotionCategory);
    // Serial.print(" Trigger: "); Serial.print(newSoundTrigger);
    // Serial.print(" Music: "); Serial.print(newMusicState);
    // Serial.print(" Sirene: "); Serial.println(newSireneState);

    emotionCategory = newEmotionCategory;
    soundTrigger = newSoundTrigger;
    musicState = newMusicState;
    sireneState = newSireneState;

    auto *payload = reinterpret_cast<SoundCmdPayload*>(canMsg.data);
    payload->emotion = emotionCategory;
    payload->sfxTrigger = soundTrigger ? 1 : 0;
    payload->backgroundMode = musicState;
    payload->siren = sireneState ? 1 : 0;

    canMsg.can_id = SoundCmdId;
    mcp2515.sendMessage(&canMsg);

    soundTimer = 0;
  }

  if (mcp2515.readMessage(&receiveMsg) == MCP2515::ERROR_OK) {
    if (receiveMsg.can_id == VoltageId) {
      auto *p = reinterpret_cast<const BatteryVoltagePayload*>(receiveMsg.data);
      batteryVoltage = (static_cast<uint16_t>(p->voltageHigh) << 8) | p->voltageLow;
    }
  }
}

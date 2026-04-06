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
elapsedMillis domeTimer;
uint16_t batteryVoltage;

uint32_t getBatteryVoltage(sensorType type) {
  switch(type) {
    case FSSP_DATAID_VFAS1: return batteryVoltage;
    default: return 0;
  }
}

unsigned int triStateToggle(int rcValue) {
  if (rcValue < 900) return 2;
  if (rcValue > 1000) return 0;
  return 1;
}

unsigned int twoStateToggle(int rcValue) {
  return rcValue > 1000;
}

uint16_t applyDomeDeadband(uint16_t inputValue) {
  const uint16_t center = 1024;
  const uint16_t deadband = 40;

  if (inputValue > 2048) {
    inputValue = 2048;
  }

  if ((inputValue >= (center - deadband)) && (inputValue <= (center + deadband))) {
    return center;
  }

  return inputValue;
}

void sendSoundMessage(uint8_t emotion, uint8_t trigger, uint8_t music, uint8_t siren) {
  canMsg.can_id = SoundCmdId;
  canMsg.can_dlc = 8;

  auto *payload = reinterpret_cast<SoundCmdPayload*>(canMsg.data);
  payload->emotion = emotion;
  payload->sfxTrigger = trigger ? 1 : 0;
  payload->backgroundMode = music;
  payload->siren = siren ? 1 : 0;
  memset(payload->reserved, 0, sizeof(payload->reserved));

  mcp2515.sendMessage(&canMsg);
}

void sendDomeMessage(uint16_t spinInput, uint8_t mode) {
  canMsg.can_id = DomeCmdId;
  canMsg.can_dlc = 8;

  auto *payload = reinterpret_cast<DomeCmdPayload*>(canMsg.data);
  payload->spinInput = spinInput;
  payload->mode = mode;
  memset(payload->reserved, 0, sizeof(payload->reserved));

  mcp2515.sendMessage(&canMsg);
}

uint8_t emotionCategory = 0;
uint8_t soundTrigger = 0;
uint8_t musicState = 0;
uint8_t sireneState = 0;
uint8_t rotationState = 0;
uint16_t domeSpinInput = 1024;

void setup() {
  fport.begin(&Serial1);
  fport.addSensor(FSSP_DATAID_VFAS1, getBatteryVoltage);

  canMsg.can_id  = 0x0F6;
  canMsg.can_dlc = 8;
  memset(canMsg.data, 0, sizeof(canMsg.data));

  // while (!Serial);
  Serial.begin(115200);
  
  mcp2515.reset();
  mcp2515.setBitrate(CAN_125KBPS, MCP_8MHZ);
  mcp2515.setNormalMode();
}

void loop() {
  uint8_t newEmotionCategory = emotionCategory;
  uint8_t newSoundTrigger = soundTrigger;
  uint8_t newMusicState = musicState;
  uint8_t newSireneState = sireneState;
  uint8_t newRotationState = rotationState;
  uint16_t newDomeSpinInput = domeSpinInput;

  uint8_t fportResult = fport.loop();
  switch (fportResult) {
    case RX_FRAME_COMPLETE:
      newEmotionCategory = triStateToggle(fport.channels[4]);
      newSoundTrigger = twoStateToggle(fport.channels[5]);
      newMusicState = triStateToggle(fport.channels[6]);
      newSireneState = triStateToggle(fport.channels[8]) > 0;
      newRotationState = twoStateToggle(fport.channels[7]);
      newDomeSpinInput = applyDomeDeadband(fport.channels[3]);
      break;
  }

  bool soundChanged =
    (newEmotionCategory != emotionCategory) ||
    (newSoundTrigger != soundTrigger) ||
    (newMusicState != musicState) ||
    (newSireneState != sireneState);

  if (soundChanged || (soundTimer > 1000)) {
    emotionCategory = newEmotionCategory;
    soundTrigger = newSoundTrigger;
    musicState = newMusicState;
    sireneState = newSireneState;

    sendSoundMessage(emotionCategory, soundTrigger, musicState, sireneState);
    soundTimer = 0;
  }

  bool domeChanged =
    (newRotationState != rotationState) ||
    (newDomeSpinInput != domeSpinInput);

  if (domeChanged || (domeTimer > 100)) {
    rotationState = newRotationState;
    domeSpinInput = newDomeSpinInput;

    sendDomeMessage(
      domeSpinInput,
      rotationState ? DOME_MODE_CONTINUOUS : DOME_MODE_LIMITED
    );

    domeTimer = 0;
  }

  if (mcp2515.readMessage(&receiveMsg) == MCP2515::ERROR_OK) {
    if (receiveMsg.can_id == VoltageId) {
      auto *p = reinterpret_cast<const BatteryVoltagePayload*>(receiveMsg.data);
      batteryVoltage = (static_cast<uint16_t>(p->voltageHigh) << 8) | p->voltageLow;
    }
  }
}
#include <stdint.h>
#include <mcp2515.h>

const canid_t SoundCmdId = 0x0F6;
struct __attribute__((packed)) SoundCmdPayload {
  uint8_t emotion;              // 0=happy, 1=sad, 2=angry
  uint8_t sfxTrigger;           // 0/1
  uint8_t backgroundMode;       // 0=off, 1=single, 2=continuous
  uint8_t siren;                // 0/1 (deathstar)
  uint8_t reserved[4];          // fill remaining bytes to reach 8
};

const canid_t VoltageId = 0x220;
struct __attribute__((packed)) BatteryVoltagePayload {
  uint8_t voltageHigh; 
  uint8_t voltageLow; 
  uint8_t reserved[6];
};

static_assert(sizeof(SoundCmdPayload) == 8, "SoundCmdPayload must be exactly 8 bytes");

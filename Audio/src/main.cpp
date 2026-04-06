#include <Arduino.h>
#include <SPI.h>
#include <mcp2515.h>
#include "../../Receiver/src/messages.h"

struct can_frame canMsg;
MCP2515 mcp2515(8);

#define AUDIO_STATUS_FREQUENCY 250

typedef struct
{
  int happyEmotion;
  int sadEmotion;
  int angryEmotion;
  int scaredEmotion;
  int overload;
  int personalityOverride;
  int museEnabled;
  int totalNumberOfWavFiles;
  float vocalizationDurtion;
  int isVocalizing;
  int channelAWav;
  int channelBWav;
  int volumeA;
} VocalizerStatus;

VocalizerStatus vocalizerStatus;

unsigned long lastAudioStatus;
char audioBuffer[256];
unsigned int audioBufferPosition = 0;
unsigned long test = 0;
unsigned long cantinaRepeat;

int parseAudioToken()
{
  char *token = strtok(NULL, ",");
  return atoi(token);
}

float parseAudioTokenToFloat()
{
  char *token = strtok(NULL, ",");
  return atof(token);
}

void setup()
{
  Serial1.begin(9600);

  // while(!Serial){}
  Serial.begin(115200);

  mcp2515.reset();
  mcp2515.setBitrate(CAN_125KBPS, MCP_8MHZ);

  mcp2515.setFilterMask(MCP2515::MASK0, false, 0x7FF);
  mcp2515.setFilter(MCP2515::RXF0, false, SoundCmdId);

  mcp2515.setFilterMask(MCP2515::MASK1, false, 0x7FF);
  mcp2515.setFilter(MCP2515::RXF2, false, SoundCmdId);

  mcp2515.setNormalMode();
}

uint8_t soundTrigger;
uint8_t musicState;
uint8_t sireneState;
long long musicRepeat;
bool musicFadeOut;
int fadeoutVolume = -1;

uint8_t musicCounter = 0;
void triggerMusic() {
  if (musicRepeat < millis()) {
    musicCounter++;
    if (musicCounter > 5) {
      musicCounter = 1;
    }

    Serial.print("Start background music: ");
    Serial.println(musicCounter);

    char buffer[9];
    sprintf(buffer, "<CA%04d>", musicCounter);
    Serial1.print("<PVA80>");
    Serial1.print(buffer);
    musicRepeat = millis() + 1000;
  }
}

void triggerSirene() {
  if (vocalizerStatus.channelBWav == -1) {
    Serial1.print("<CB0500>");
    vocalizerStatus.channelBWav = 500;
  }
}

bool updateAudioStatus() {
  if ((lastAudioStatus + AUDIO_STATUS_FREQUENCY) < millis()) {
    lastAudioStatus = millis();
    Serial1.print("<QD><QVV>");
  }

  if (Serial1.available()) {
    char c = Serial1.read();
    if ((audioBufferPosition > 0) || ((c == '<') && (audioBufferPosition == 0)))
    {
      audioBuffer[audioBufferPosition] = c;

      if (c == '>') {
        audioBuffer[audioBufferPosition + 1] = 0;
        char *type = strtok(&audioBuffer[1], ",");

        if (strcmp(type, "QD") == 0) {
          vocalizerStatus.happyEmotion = parseAudioToken();               // QEH
          vocalizerStatus.sadEmotion = parseAudioToken();                 // QES
          vocalizerStatus.angryEmotion = parseAudioToken();               // QEM
          vocalizerStatus.scaredEmotion = parseAudioToken();              // QEC
          vocalizerStatus.personalityOverride = parseAudioToken();        // QO
          vocalizerStatus.museEnabled = parseAudioToken();                // QM
          vocalizerStatus.totalNumberOfWavFiles = parseAudioToken();      // QF
          vocalizerStatus.vocalizationDurtion = parseAudioTokenToFloat(); // QT
          vocalizerStatus.isVocalizing = parseAudioToken();               // QPV
          vocalizerStatus.channelAWav = parseAudioToken();                // QPA
          vocalizerStatus.channelBWav = parseAudioToken();                // QPB

          if (vocalizerStatus.overload && !vocalizerStatus.isVocalizing) {
            vocalizerStatus.overload = 0;
          }
        } else if (strcmp(type, "QVV") == 0) {
          vocalizerStatus.volumeA = parseAudioToken();
        } else {
          Serial.print("Received unknown audio package - ");
          Serial.println(type);
        }

        audioBufferPosition = 0;
        return true;
      } else {
        audioBufferPosition++;
        if (audioBufferPosition >= sizeof(audioBuffer)) {
          Serial.println("Audio buffer overrun!");
          audioBufferPosition = 0;
        }
      }
    }
  }

  return false;
}

void loop()
{
  if (updateAudioStatus()) {
    if ((musicState == 2) && (vocalizerStatus.channelAWav == -1)) {
      triggerMusic();
    }
    
    if (sireneState) {
      triggerSirene();
    }

    if (musicFadeOut) {
      if (fadeoutVolume == -1) {
        fadeoutVolume = vocalizerStatus.volumeA;
      } else if (fadeoutVolume > 0) {
        fadeoutVolume = max(0, fadeoutVolume - 4);
        Serial1.print("<PVA"); Serial1.print(fadeoutVolume); Serial1.print(">");
      } else {
        Serial.println("Done fading out music track");
        fadeoutVolume = -1;
        musicFadeOut = false;
        Serial1.print("<PSA>");
      }
    }
  }

  if (mcp2515.readMessage(&canMsg) == MCP2515::ERROR_OK) {
    if (canMsg.can_id == SoundCmdId) {
      auto *payload = reinterpret_cast<SoundCmdPayload *>(canMsg.data);

      if (payload->sfxTrigger != soundTrigger) {
        soundTrigger = payload->sfxTrigger;
        if (soundTrigger && !vocalizerStatus.isVocalizing) {
          Serial.println("Triggering emotion");
          switch (payload->emotion) {
          case 0:
            Serial1.print("<SH0>");
            break;
          case 1:
            Serial1.print("<SS0>");
            break;
          case 2:
            Serial1.print("<SM0>");
            break;
          }
        }
      }

      if (musicState != payload->backgroundMode) {
        musicState = payload->backgroundMode;
        if (musicState == 0) {
          if (vocalizerStatus.channelAWav != -1) {
            Serial.println("Fading out background music");
            fadeoutVolume = -1;
            musicFadeOut = true;
          }
        } else if (vocalizerStatus.channelAWav == -1) {
          triggerMusic();
        }
      }

      if (sireneState != payload->siren) {
        if (sireneState) {
          triggerSirene();
        }
        sireneState = payload->siren;
      }
    }
  }
}

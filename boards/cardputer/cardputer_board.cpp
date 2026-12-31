#include "cardputer_board.h"
#include <driver/adc.h>
#include <esp_adc_cal.h>
#include "target.h"

void CardputerBoard::begin() {
  // Keep the card deselected until it is mounted.
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  loraSpi.begin(PIN_SD_SCLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
}

// Battery on GPIO10 (ADC1 channel 9) through a 2:1 divider. The same circuit
// and the same reading as the Cardputer ADV's (cardputer_adv/cardputer_board.cpp).
uint16_t CardputerBoard::getBattMilliVolts() {
  static esp_adc_cal_characteristics_t chars;
  static bool ready = false;
  if (!ready) {
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(ADC1_CHANNEL_9, ADC_ATTEN_DB_11);   // "DB_11" is the 12 dB setting
    esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_11, ADC_WIDTH_BIT_12, 1100, &chars);
    ready = true;
  }
  static uint32_t lastAt = 0;
  static uint32_t smooth = 0;   // mV * 4
  uint32_t now = millis();
  if (smooth && now - lastAt < 2000) return (uint16_t)(smooth / 4);
  lastAt = now;
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += esp_adc_cal_raw_to_voltage(adc1_get_raw(ADC1_CHANNEL_9), &chars);
  uint32_t mv = sum / 8 * 2;
  if (!smooth || mv * 4 > smooth + 4 * 150 || mv * 4 + 4 * 150 < smooth) smooth = mv * 4;
  else smooth = (smooth * 3 + mv * 4) / 4;
  return (uint16_t)(smooth / 4);
}

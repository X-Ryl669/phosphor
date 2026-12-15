#ifdef BOARD_TOUCH349

#include "Mic.h"
#include "Radio.h"
#include <driver/i2c_master.h>
#include <driver/i2s_std.h>

#define MIC_DIN_PIN 6
#define MIC_MCLK_PIN 7
#define MIC_BCLK_PIN 15
#define MIC_WS_PIN 46

static I2cMasterBus *bus = nullptr;
static i2c_master_dev_handle_t adc = nullptr;
static int adc_addr = -2;  // -2 = not probed yet
static i2s_chan_handle_t rx = nullptr;

void Mic_Begin(I2cMasterBus *b) { bus = b; }

int Mic_Address()
{
  if (adc_addr != -2 || !bus) return adc_addr == -2 ? -1 : adc_addr;
  adc_addr = -1;
  for (uint8_t a = 0x40; a <= 0x43; a++) {
    if (i2c_master_probe(bus->Get_I2cBusHandle(), a, 50) == ESP_OK) {
      adc_addr = a;
      break;
    }
  }
  return adc_addr;
}

// ---------------------------------------------------------------------------------------------------------------
// ES7210: a minimal setup after Espressif's esp_codec_dev driver. Slave, standard I2S, 16 bit, MIC1 and MIC2 on the
// left and right slots, MCLK = 256 fs at 16 kHz.

static bool adcWrite(uint8_t reg, uint8_t val)
{
  uint8_t b[2] = { reg, val };
  return i2c_master_transmit(adc, b, 2, 50) == ESP_OK;
}

static bool adcRead(uint8_t reg, uint8_t &val) { return i2c_master_transmit_receive(adc, &reg, 1, &val, 1, 50) == ESP_OK; }

// gain register: 0..10 = 0..30 dB in 3 dB steps, then 33, 34.5, 36, 37.5 dB
static uint8_t gainCode(int db)
{
  if (db <= 30) return (uint8_t)(max(0, db) / 3);
  if (db < 34) return 0x0B;
  if (db < 36) return 0x0C;
  if (db < 37) return 0x0D;
  return 0x0E;
}

static bool adcBegin(int gain_db, String *note)
{
  if (!adc) {
    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = (uint16_t)adc_addr;
    cfg.scl_speed_hz = 300000;
    if (i2c_master_bus_add_device(bus->Get_I2cBusHandle(), &cfg, &adc) != ESP_OK) {
      adc = nullptr;
      if (note) *note = "add device failed";
      return false;
    }
  }
  bool ok = adcWrite(0x00, 0xFF);  // reset
  delay(10);
  ok &= adcWrite(0x00, 0x32);
  ok &= adcWrite(0x01, 0x3F);  // clocks off while configuring
  ok &= adcWrite(0x09, 0x30);  // power-up timing
  ok &= adcWrite(0x0A, 0x30);
  ok &= adcWrite(0x23, 0x2A);  // high-pass filters
  ok &= adcWrite(0x22, 0x0A);
  ok &= adcWrite(0x21, 0x2A);
  ok &= adcWrite(0x20, 0x0A);
  uint8_t mode = 0;
  ok &= adcRead(0x08, mode);
  ok &= adcWrite(0x08, mode & ~0x01);  // slave
  ok &= adcWrite(0x40, 0x43);  // analog power, VDDM 3.3 V
  ok &= adcWrite(0x41, 0x70);  // mic bias 2.87 V
  ok &= adcWrite(0x42, 0x70);
  ok &= adcWrite(0x02, 0x81);  // 4.096 MHz / 16 kHz: adc_div 1, dll on
  ok &= adcWrite(0x07, 0x20);  // OSR
  ok &= adcWrite(0x04, 0x01);  // LRCK = MCLK / 256
  ok &= adcWrite(0x05, 0x00);
  ok &= adcWrite(0x11, 0x60);  // 16 bit, standard I2S
  ok &= adcWrite(0x12, 0x00);  // no TDM
  uint8_t g = 0x10 | gainCode(gain_db);
  for (uint8_t r = 0x43; r <= 0x46; r++) ok &= adcWrite(r, g);  // mic on, gain
  for (uint8_t r = 0x47; r <= 0x4A; r++) ok &= adcWrite(r, 0x08);  // mic power
  ok &= adcWrite(0x4B, 0x00);  // MIC1/2 powered
  ok &= adcWrite(0x4C, 0x00);  // MIC3/4 powered
  ok &= adcWrite(0x06, 0x00);  // out of power down
  ok &= adcWrite(0x01, 0x00);  // all clocks on
  ok &= adcWrite(0x00, 0x71);  // release the state machine (the driver's last step; without it the data stays 0)
  ok &= adcWrite(0x00, 0x41);
  if (note) {
    uint8_t id1 = 0, id2 = 0;
    adcRead(0x3D, id1);
    adcRead(0x3E, id2);
    char s[48];
    snprintf(s, sizeof(s), "chip id 0x%02X%02X, regs", id1, id2);
    *note = s;
    static const uint8_t dump[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x11, 0x12, 0x14, 0x15, 0x40, 0x41, 0x43, 0x44, 0x4B, 0x4C };
    for (uint8_t r : dump) {
      uint8_t v = 0;
      adcRead(r, v);
      snprintf(s, sizeof(s), " %02X=%02X", r, v);
      *note += s;
    }
    if (!ok) *note += ", some writes failed";
  }
  return ok;
}

static void adcSleep()
{
  if (!adc) return;
  adcWrite(0x4B, 0xFF);
  adcWrite(0x4C, 0xFF);
  adcWrite(0x06, 0x07);
  adcWrite(0x01, 0x3F);
}

bool Mic_Start(int gain_db, String *note)
{
  if (rx) return true;
  if (!bus || Mic_Address() < 0) {
    if (note) *note = "no ES7210 on the I2C bus";
    return false;
  }
  if (Radio_On() || Radio_State() != RadioState::Off) {
    if (note) *note = "the radio is on";
    return false;
  }
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  chan.dma_desc_num = 10;
  chan.dma_frame_num = 240;  // 10 x 15 ms of headroom (a WebSocket write can stall a moment)
  if (i2s_new_channel(&chan, nullptr, &rx) != ESP_OK) {
    rx = nullptr;
    if (note) *note = "i2s_new_channel failed";
    return false;
  }
  i2s_std_config_t std = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MIC_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = (gpio_num_t)MIC_MCLK_PIN,
      .bclk = (gpio_num_t)MIC_BCLK_PIN,
      .ws = (gpio_num_t)MIC_WS_PIN,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)MIC_DIN_PIN,
      .invert_flags = {},
    },
  };
  std.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_channel_init_std_mode(rx, &std) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) {
    i2s_del_channel(rx);
    rx = nullptr;
    Radio_ReclaimPins();
    if (note) *note = "i2s init failed";
    return false;
  }
  adcBegin(gain_db, note);  // the ADC wants MCLK running while it starts
  return true;
}

bool Mic_Running() { return rx != nullptr; }

int Mic_ReadStereo(int16_t *lr, int frames, uint32_t timeout_ms)
{
  if (!rx) return 0;
  size_t got = 0;
  i2s_channel_read(rx, lr, frames * 4, &got, timeout_ms);
  return got / 4;
}

bool Mic_ReadMono(int16_t *out, int n, int gain, uint32_t timeout_ms)
{
  static int16_t lr[240 * 2];
  int done = 0;
  uint32_t t0 = millis();
  while (done < n) {
    int want = min(n - done, 240);
    int got = Mic_ReadStereo(lr, want, timeout_ms);
    for (int i = 0; i < got; i++) {
      int v = lr[i * 2] * gain;
      out[done + i] = (int16_t)constrain(v, -32768, 32767);
    }
    done += got;
    if (millis() - t0 > timeout_ms) return done >= n;
  }
  return true;
}

void Mic_Stop()
{
  if (!rx) return;
  i2s_channel_disable(rx);
  adcSleep();
  i2s_del_channel(rx);
  rx = nullptr;
  Radio_ReclaimPins();  // MCLK, BCLK and WS back to the speaker
}

#endif

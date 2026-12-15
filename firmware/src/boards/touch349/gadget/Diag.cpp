#ifdef BOARD_TOUCH349

#include "Diag.h"
#include "Radio.h"
#include <driver/i2c_master.h>
#include <driver/i2s_std.h>
#include <esp_heap_caps.h>
#include <math.h>

// The microphone path as Waveshare's xiaozhi port describes it: ES7210 on the main I2C bus, its data on GPIO6, clocks
// shared with the speaker (MCLK 7, BCLK 15, WS 46). The test borrows those clock pins on I2S1 and gives them back to
// the radio's I2S0 after, so it runs only while the radio is off.
#define MIC_DIN_PIN 6
#define MIC_MCLK_PIN 7
#define MIC_BCLK_PIN 15
#define MIC_WS_PIN 46
#define MIC_RATE 16000

static I2cMasterBus *bus = nullptr;

void Diag_Begin(I2cMasterBus *b) { bus = b; }

static String memJson()
{
  auto block = [](const char *name, uint32_t caps) {
    char s[160];
    snprintf(s, sizeof(s), "\"%s\":{\"free\":%u,\"largest\":%u,\"min_free\":%u,\"total\":%u}", name,
             (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps),
             (unsigned)heap_caps_get_minimum_free_size(caps), (unsigned)heap_caps_get_total_size(caps));
    return String(s);
  };
  return "\"mem\":{" + block("internal", MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) + "," +
         block("dma", MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) + "," + block("psram", MALLOC_CAP_SPIRAM) + "}";
}

static const char *knownName(uint8_t a)
{
  switch (a) {
    case 0x18: return "ES8311 (speaker DAC)";
    case 0x20: return "TCA9554 (IO expander)";
    case 0x40: case 0x41: case 0x42: case 0x43: return "ES7210? (microphone ADC)";
    case 0x51: return "RTC";
    case 0x6A: case 0x6B: return "IMU";
    default: return "";
  }
}

static String scanJson(int &es7210)
{
  es7210 = -1;
  if (!bus) return "\"i2c\":null";
  String s = "\"i2c\":[";
  bool first = true;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (i2c_master_probe(bus->Get_I2cBusHandle(), a, 50) != ESP_OK) continue;
    if (a >= 0x40 && a <= 0x43 && es7210 < 0) es7210 = a;
    char e[80];
    snprintf(e, sizeof(e), "%s{\"addr\":\"0x%02X\",\"name\":\"%s\"}", first ? "" : ",", a, knownName(a));
    s += e;
    first = false;
  }
  return s + "]";
}

// ---------------------------------------------------------------------------------------------------------------
// ES7210: a minimal setup after Espressif's esp_codec_dev driver. Slave, standard I2S, 16 bit, MIC1 and MIC2 on the
// left and right slots, MCLK = 256 fs at 16 kHz, 30 dB gain.

static i2c_master_dev_handle_t adc = nullptr;

static bool adcWrite(uint8_t reg, uint8_t val)
{
  uint8_t b[2] = { reg, val };
  return i2c_master_transmit(adc, b, 2, 50) == ESP_OK;
}

static bool adcRead(uint8_t reg, uint8_t &val) { return i2c_master_transmit_receive(adc, &reg, 1, &val, 1, 50) == ESP_OK; }

static bool adcBegin(uint8_t addr, String &note)
{
  if (!adc) {
    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = addr;
    cfg.scl_speed_hz = 300000;
    if (i2c_master_bus_add_device(bus->Get_I2cBusHandle(), &cfg, &adc) != ESP_OK) {
      adc = nullptr;
      note = "add device failed";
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
  for (uint8_t r = 0x43; r <= 0x46; r++) ok &= adcWrite(r, 0x1A);  // mic on, 30 dB
  for (uint8_t r = 0x47; r <= 0x4A; r++) ok &= adcWrite(r, 0x08);  // mic power
  ok &= adcWrite(0x4B, 0x00);  // MIC1/2 powered
  ok &= adcWrite(0x4C, 0x00);  // MIC3/4 powered
  ok &= adcWrite(0x06, 0x00);  // out of power down
  ok &= adcWrite(0x01, 0x00);  // all clocks on
  ok &= adcWrite(0x00, 0x71);  // release the state machine (the driver's last step)
  ok &= adcWrite(0x00, 0x41);
  uint8_t id1 = 0, id2 = 0;
  adcRead(0x3D, id1);
  adcRead(0x3E, id2);
  char s[48];
  snprintf(s, sizeof(s), "chip id 0x%02X%02X", id1, id2);
  note = s;
  note += ", regs";
  static const uint8_t dump[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x11, 0x12, 0x14, 0x15, 0x40, 0x41, 0x43, 0x44, 0x4B, 0x4C };
  for (uint8_t r : dump) {
    uint8_t v = 0;
    adcRead(r, v);
    snprintf(s, sizeof(s), " %02X=%02X", r, v);
    note += s;
  }
  if (!ok) note += ", some writes failed";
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

struct Level {
  int64_t sum = 0;
  uint64_t sq = 0;
  int peak = 0;
  int16_t lo = 32767, hi = -32768;
  void add(int16_t v)
  {
    sum += v;
    sq += (int32_t)v * v;
    if (abs(v) > peak) peak = abs(v);
    if (v < lo) lo = v;
    if (v > hi) hi = v;
  }
  String json(const char *name, uint32_t n) const
  {
    double mean = n ? (double)sum / n : 0, rms = n ? sqrt((double)sq / n - mean * mean) : 0;
    char s[160];
    snprintf(s, sizeof(s), "\"%s\":{\"mean\":%.1f,\"rms\":%.1f,\"rms_dbfs\":%.1f,\"peak\":%d,\"min\":%d,\"max\":%d}", name,
             mean, rms, rms > 0 ? 20 * log10(rms / 32768.0) : -999.0, peak, lo, hi);
    return String(s);
  }
};

static String micJson(int addr, int ms)
{
  if (addr < 0) return "\"mic\":{\"error\":\"no ES7210 on the I2C bus\"}";
  if (Radio_On() || Radio_State() != RadioState::Off) return "\"mic\":{\"error\":\"stop the radio first\"}";
  ms = constrain(ms, 200, 5000);

  i2s_chan_handle_t rx = nullptr;
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  chan.dma_desc_num = 4;
  chan.dma_frame_num = 256;
  if (i2s_new_channel(&chan, nullptr, &rx) != ESP_OK) return "\"mic\":{\"error\":\"i2s_new_channel failed\"}";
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
  String err;
  if (i2s_channel_init_std_mode(rx, &std) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) err = "i2s init failed";

  String note;
  bool adc_ok = err.length() ? false : adcBegin((uint8_t)addr, note);  // the ADC wants MCLK running while it starts

  Level left, right;
  uint32_t frames = 0, zero_frames = 0;
  if (!err.length()) {
    static int16_t buf[512];
    uint32_t t0 = millis(), settle = 150;  // skip the ADC's start-up
    while (millis() - t0 < (uint32_t)ms + settle) {
      size_t got = 0;
      if (i2s_channel_read(rx, buf, sizeof(buf), &got, 100) != ESP_OK) continue;
      if (millis() - t0 < settle) continue;
      for (size_t i = 0; i + 1 < got / 2; i += 2) {
        left.add(buf[i]);
        right.add(buf[i + 1]);
        if (!buf[i] && !buf[i + 1]) zero_frames++;
        frames++;
      }
    }
    i2s_channel_disable(rx);
  }
  adcSleep();
  i2s_del_channel(rx);
  Radio_ReclaimPins();  // MCLK, BCLK and WS back to the speaker

  String s = "\"mic\":{\"addr\":\"0x" + String(addr, HEX) + "\",\"setup_ok\":" + (adc_ok ? "true" : "false") +
             ",\"note\":\"" + note + "\"";
  if (err.length()) return s + ",\"error\":\"" + err + "\"}";
  s += ",\"rate\":" + String(MIC_RATE) + ",\"ms\":" + String(ms) + ",\"frames\":" + String(frames) +
       ",\"zero_frames\":" + String(zero_frames) + "," + left.json("left_mic1", frames) + "," +
       right.json("right_mic2", frames) + "}";
  return s;
}

String Diag_Report(bool mic_test, int mic_ms)
{
  int es7210 = -1;
  String s = "{" + memJson() + "," + scanJson(es7210);
  if (mic_test) s += "," + micJson(es7210, mic_ms);
  return s + "}";
}

#endif

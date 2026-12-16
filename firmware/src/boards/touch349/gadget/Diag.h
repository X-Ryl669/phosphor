#pragma once

// Diagnostics for the voice-assistant work (GET /diag): internal RAM and PSRAM in detail, a scan of the main I2C bus,
// and, with mic=1, a short recording from the ES7210 microphone ADC with its levels per channel.

#include <Arduino.h>
#include "../../../hw/i2c_bsp.h"

void Diag_Begin(I2cMasterBus *bus);
// opus_complexity >= 0 also times an Opus encode/decode run (16 kHz, 60 ms frames), its stack in PSRAM or internal RAM.
String Diag_Duplex(int mic_db, int ref_db, int vol, const String &pokes = "");  // speaker and mics at once: is MIC3 the echo reference?
String Diag_AecOver(int16_t *pairs, int frames, int mode);  // the canceller over a recording
String Diag_DuplexRecord(int mic_db, int ref_db, int vol, int ms, int mode, int16_t **pairs, int *frames);
String Diag_Report(bool mic_test, int mic_ms, int opus_complexity = -1, bool opus_psram = true);

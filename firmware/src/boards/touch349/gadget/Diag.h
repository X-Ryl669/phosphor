#pragma once

// Diagnostics for the voice-assistant work (GET /diag): internal RAM and PSRAM in detail, a scan of the main I2C bus,
// and, with mic=1, a short recording from the ES7210 microphone ADC with its levels per channel.

#include <Arduino.h>
#include "../../../hw/i2c_bsp.h"

void Diag_Begin(I2cMasterBus *bus);
String Diag_Report(bool mic_test, int mic_ms);

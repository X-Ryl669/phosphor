#pragma once

// The board's microphones: an ES7210 ADC on the main I2C bus, its data on GPIO6, its clocks shared with the speaker
// (MCLK 7, BCLK 15, WS 46). While the mic runs it borrows those clock pins on I2S1 (master, 16 kHz, 16 bit stereo:
// MIC1 left, MIC2 right); Mic_Stop gives them back to the radio's I2S0. So the mic and the speaker take turns, and
// the radio must be off while the mic is on.

#include <Arduino.h>
#include "../../../hw/i2c_bsp.h"

constexpr int MIC_RATE = 16000;

void Mic_Begin(I2cMasterBus *bus);
// The ADC's I2C address (0x40..0x43), -1 if none answered. Probes the bus the first time.
int Mic_Address();
// Starts the ADC and the I2S1 channel. gain_db: 0..37 (rounded to the ADC's steps). note gets the chip id and a register
// dump (for /diag). False if the radio is on, there is no ADC or I2S fails.
bool Mic_Start(int gain_db = 30, String *note = nullptr);
bool Mic_Running();
// Reads up to frames stereo frames (L, R interleaved); returns how many came within timeout_ms.
int Mic_ReadStereo(int16_t *lr, int frames, uint32_t timeout_ms);
// Reads exactly n mono samples (MIC1), times gain; false on a timeout.
bool Mic_ReadMono(int16_t *out, int n, int gain = 1, uint32_t timeout_ms = 200);
// Stops the channel, puts the ADC to sleep and hands the clock pins back to the speaker.
void Mic_Stop();

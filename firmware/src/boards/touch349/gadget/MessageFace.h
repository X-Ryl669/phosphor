#pragma once

// The message page (POST /text, design/message): the title and the text drawn the way each machine would. VFD: a
// departure board with a blinking envelope; C64-style: loading from tape, the border in raster bars; Amiga-style: a
// Workbench System Request; 2600-style: the cartridge screen, a color band per line. The text takes the biggest size
// it fits in.

#include <Arduino.h>

void MessageFace_Draw(const String &title, const String &text, const char *hhmm);
uint32_t MessageFace_FrameMs();  // how often the page moves (blink, raster bars)
bool MessageFace_OwnBorder();     // the page draws the whole screen: no theme border over it

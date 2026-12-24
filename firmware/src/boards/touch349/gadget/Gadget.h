#pragma once

// The retro desk gadget on the 3.49 bar (design/retro, direction A): its own pages, swiped left/right, each drawn in
// the VFD look: clock, alarm, lamp, radio, weather, aquarium, snow globe, countdown and a few ambient scenes.
// Vertical swipes change the volume everywhere. The board feeds it gestures and button presses.

#include <Arduino.h>
#include "../../../core/Board.h"
#include "../../../hw/i2c_bsp.h"

enum class Gesture { Tap, LongPress, SwipeLeft, SwipeRight, SwipeUp, SwipeDown };

// Two touches closer together than this are one double tap: on the dark glass it wakes straight to the lamp card,
// on any card with the screen on it puts the screen off. (The physical key has its own DOUBLE_TAP_MS in firmware.ino.)
constexpr uint32_t TOUCH_DOUBLE_TAP_MS = 500;

void Gadget_Begin(uint16_t *canvas, I2cMasterBus *bus, void (*amp)(bool on));
// Every loop: alarm, timer phases, beeps.
void Gadget_Tick(const DateTime &now);
// Pages the gadget draws itself (into the canvas given to Gadget_Begin).
bool Gadget_Draws(Mode m);
void Gadget_Render(const DateTime &now);
// Redraw period of the current page, 0 = only when something changes.
uint32_t Gadget_FrameMs(Mode m);
void Gadget_Gesture(Gesture g, int x, int y);
// A tap that lands on an action marks itself consumed: two action taps in a row are an action sequence (tapping +1 h
// again), not the double tap that switches the screen off. The board reads this after every tap gesture.
void Gadget_MarkTapConsumed();
bool Gadget_TapConsumed();
// The second touch of a double tap on the dark glass: the board has woken the screen, go straight to the lamp card.
void Gadget_WakeLamp();
// The board turns the screen on: resume to the page the wake setting names ("dynamic" keeps the one that was up).
void Gadget_WakeResume();
// The pages the wake setting can name: the ring pages in ring order, then the alarm and the lamp.
int Gadget_WakeCount();
const char *Gadget_WakeKey(int i);
const char *Gadget_WakeName(int i);  // in the settings language
// A finger just touched down (before any gesture is known). True = an open app (a game) acts on it right now: the board
// then sends no tap, swipe or vertical swipe for this touch, only a LongPress if the finger stays.
bool Gadget_TouchDown(int x, int y);
// The finger left the screen (after any gesture): ends push to talk on the assistant page.
void Gadget_TouchUp();
// The pages of the swipe ring, for the settings: index 0..Gadget_PageCount()-1 in ring order (a page without content,
// like Play before it has an app, is not listed). Clock and Settings can never be hidden.
int Gadget_PageCount();
const char *Gadget_PageName(int i);  // in the language of the settings
bool Gadget_PageCanHide(int i);
bool Gadget_PageShown(int i);
void Gadget_PageSetShown(int i, bool shown);  // saved in the settings file ("hide=")
// A back button was pressed; true if the gadget used it (stopping a ringing alarm), then the board ignores it.
bool Gadget_ButtonPressed();
// HTTP /cmd: radio (station index | next | stop | toggle), vol (0..100), alarm (HH:MM | on | off | snooze | stop |
// ring | skip, on the first alarm), timer (start |
// reset | +N / -N minutes | seconds), sky (preview a Sky index, "n" suffix = night, -1 = the real one). Answers with
// the gadget state as JSON; empty for an unknown command.
String Gadget_Command(const String &name, const String &arg);

#pragma once

// The assistant page (design/assistant): on the left KITT's voice box and scanner, in the car's reds on every theme,
// or a bot face drawn the way each machine would; on the right the state and the words. Chosen with assist= in the
// settings.

void AssistantFace_Draw(const char *hhmm);

// The "i" key (bottom right, while ready) opens a guide of phrases to say: five pages, tap the left or right half to
// turn them, "i" again (or 30 s) closes it. Tips rotate on the ready screen meanwhile.
bool AssistantFace_Tap(int x, int y);  // true = the face used the tap (the key or the guide)
void AssistantFace_Close();

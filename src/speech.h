#pragma once
#include <windows.h>

typedef enum { SPEECH_READY, SPEECH_NO_VOICE, SPEECH_NO_OUTPUT } SpeechAvailability;

/* Check from visible Settings without keeping the speech engine loaded. */
SpeechAvailability Speech_Check(void);
HRESULT Speech_Say(const wchar_t *text);
/* S_FALSE while playing. Releases the voice when playback ends. */
HRESULT Speech_Finish(void);
void Speech_Close(void);

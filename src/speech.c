#define COBJMACROS
#include <windows.h>
#include <sapi.h>
#include "speech.h"

static ISpVoice *voice;
static BOOL initialized;

static HRESULT OpenVoice(ISpVoice **instance, BOOL *ownsCom)
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return hr;
    *ownsCom = SUCCEEDED(hr);
    hr = CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_INPROC_SERVER,
                          &IID_ISpVoice, (void **)instance);
    if (FAILED(hr) && *ownsCom) {
        CoUninitialize();
        *ownsCom = FALSE;
    }
    return hr;
}

SpeechAvailability Speech_Check(void)
{
    ISpVoice *probe = NULL;
    BOOL ownsCom = FALSE;
    if (FAILED(OpenVoice(&probe, &ownsCom))) return SPEECH_NO_VOICE;
    SpeechAvailability result = SPEECH_NO_VOICE;
    ISpObjectToken *token = NULL;
    if (SUCCEEDED(ISpVoice_GetVoice(probe, &token)) && token) {
        ISpObjectToken_Release(token);
        ISpStreamFormat *output = NULL;
        result = SPEECH_NO_OUTPUT;
        if (SUCCEEDED(ISpVoice_GetOutputStream(probe, &output)) && output) {
            ISpStreamFormat_Release(output);
            result = SPEECH_READY;
        }
    }
    ISpVoice_Release(probe);
    if (ownsCom) CoUninitialize();
    return result;
}

HRESULT Speech_Say(const wchar_t *text)
{
    HRESULT hr = voice ? S_OK : OpenVoice(&voice, &initialized);
    if (SUCCEEDED(hr))
        hr = ISpVoice_Speak(voice, text, SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
    if (FAILED(hr)) Speech_Close();
    return hr;
}

HRESULT Speech_Finish(void)
{
    if (!voice) return S_OK;
    HRESULT hr = ISpVoice_WaitUntilDone(voice, 0);
    if (hr == S_FALSE) return hr;
    if (SUCCEEDED(hr)) {
        SPVOICESTATUS status;
        hr = ISpVoice_GetStatus(voice, &status, NULL);
        if (SUCCEEDED(hr)) hr = status.hrLastResult;
    }
    Speech_Close();
    return hr;
}

void Speech_Close(void)
{
    if (voice) {
        ISpVoice_Speak(voice, NULL, SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL);
        ISpVoice_Release(voice);
        voice = NULL;
    }
    if (initialized) {
        CoUninitialize();
        initialized = FALSE;
    }
}

#define COBJMACROS
#include <windows.h>
#include <sapi.h>
#include "speech.h"

static ISpVoice *voice;
static BOOL initialized;

HRESULT Speech_Say(const wchar_t *text)
{
    if (!voice) {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return hr;
        initialized = SUCCEEDED(hr);
        hr = CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_INPROC_SERVER,
                              &IID_ISpVoice, (void **)&voice);
        if (FAILED(hr)) {
            Speech_Close();
            return hr;
        }
    }
    return ISpVoice_Speak(voice, text, SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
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

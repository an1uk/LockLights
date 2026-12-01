/* Only the private-desktop Store test includes these substitutes. Feed the
 * controller observed lock states, reject Keep requests and capture the
 * words sent to speech, without affecting the user's keyboard or speakers. */
static void FixtureRead(BOOL states[LOCK_COUNT])
{
    HWND window = FindWindowW(WND_CLASS, NULL);
    UINT_PTR mask = (UINT_PTR)GetPropW(window, L"LockLights.TestStates");
    for (int i = 0; i < LOCK_COUNT; i++) states[i] = (mask & (1U << i)) != 0;
}

static BOOL FixturePress(int lock)
{
    HWND window = FindWindowW(WND_CLASS, NULL);
    SetPropW(window, L"LockLights.TestRejected", (HANDLE)(UINT_PTR)(lock + 1));
    return FALSE;
}

static SpeechAvailability FixtureCheckSpeech(void)
{
    HWND window = FindWindowW(WND_CLASS, NULL);
    return (SpeechAvailability)(UINT_PTR)GetPropW(window, L"LockLights.TestSpeechAvailability");
}

static HRESULT FixtureSay(const wchar_t *text)
{
    HWND window = FindWindowW(WND_CLASS, NULL);
    UINT_PTR count = (UINT_PTR)GetPropW(window, L"LockLights.TestSpeechCount");
    SetWindowTextW(window, text);
    SetPropW(window, L"LockLights.TestSpeechCount", (HANDLE)(count + 1));
    return S_OK;
}

static HRESULT FixtureFinish(void)
{
    HWND window = FindWindowW(WND_CLASS, NULL);
    return GetPropW(window, L"LockLights.TestPlaybackError") ? E_FAIL : S_OK;
}

#define Locks_Read  FixtureRead
#define Locks_Press FixturePress
#define Speech_Say  FixtureSay
#define Speech_Check FixtureCheckSpeech
#define Speech_Finish FixtureFinish

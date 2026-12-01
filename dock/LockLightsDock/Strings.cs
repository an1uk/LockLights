using System;
using System.Collections.Generic;

namespace LockLightsDock;

/// <summary>The add-on's text, in LockLights' own language: read from the
/// string tables compiled into LockLights.exe (src/lang/*.rc), so there is
/// one set of translations and the add-on always matches the app. LockLights
/// publishes the language it uses as a property on its window, which also
/// makes "Automatic" resolve the same way in both.</summary>
internal static class Strings
{
    // String IDs from src/resource.h.
    internal const uint ShortNameBase = 105; // + lock index: "Caps", "Num"...
    internal const uint On = 200;
    internal const uint Off = 201;
    internal const uint NotRunning = 350;
    internal const uint Start = 351;
    internal const uint Toggle = 352;

    private const ushort English = 0x0409;
    private const string LangProp = "LockLights.Lang";
    private static readonly uint[] Needed = [105, 106, 107, 108, 109, On, Off, NotRunning, Start, Toggle];

    private static readonly Dictionary<uint, string> Loaded = [];
    private static string _exe = string.Empty;
    private static ushort _lang;

    /// <summary>A key that changes whenever the text would.</summary>
    internal static string Key => _exe + "|" + _lang;

    /// <summary>Use the language of the running LockLights (window hwnd,
    /// exe path exe). Cheap when nothing changed.</summary>
    internal static void Follow(IntPtr hwnd, string? exe)
    {
        ushort lang = (ushort)Native.GetProp(hwnd, LangProp);
        if (lang == 0 || string.IsNullOrEmpty(exe))
        {
            return; // an older LockLights: keep what we have (English at first)
        }

        if (lang == _lang && exe == _exe)
        {
            return;
        }

        _lang = lang;
        _exe = exe;
        Loaded.Clear();
        Load(exe, lang);
    }

    /// <summary>The string with this ID, or the English text given.</summary>
    internal static string Get(uint id, string english) =>
        Loaded.TryGetValue(id, out string? s) && s.Length > 0 ? s : english;

    private static void Load(string exe, ushort lang)
    {
        // As data only: nothing in the exe runs.
        IntPtr module = Native.LoadLibraryEx(exe, IntPtr.Zero, Native.LoadLibraryAsDatafile | Native.LoadLibraryAsImageResource);
        if (module == IntPtr.Zero)
        {
            return;
        }

        try
        {
            foreach (uint id in Needed)
            {
                string? s = Native.ResourceString(module, id, lang) ?? Native.ResourceString(module, id, English);
                if (s != null)
                {
                    Loaded[id] = s;
                }
            }
        }
        finally
        {
            Native.FreeLibrary(module);
        }
    }
}

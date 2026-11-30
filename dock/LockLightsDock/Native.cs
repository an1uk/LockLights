using System;
using System.Runtime.InteropServices;
using System.Text;

namespace LockLightsDock;

/// <summary>The few Win32 calls the add-on needs (source-generated, so
/// they work with Native AOT).</summary>
internal static partial class Native
{
    [LibraryImport("user32.dll", EntryPoint = "FindWindowW", StringMarshalling = StringMarshalling.Utf16)]
    internal static partial IntPtr FindWindow(string className, string? windowName);

    [LibraryImport("user32.dll", EntryPoint = "PostMessageW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static partial bool PostMessage(IntPtr hwnd, uint msg, nuint wParam, nint lParam);

    [LibraryImport("user32.dll", EntryPoint = "RegisterWindowMessageW", StringMarshalling = StringMarshalling.Utf16)]
    internal static partial uint RegisterWindowMessage(string name);

    [LibraryImport("user32.dll")]
    internal static partial short GetKeyState(int vk);

    [LibraryImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static unsafe partial bool GetKeyboardState(byte* state);

    [LibraryImport("user32.dll")]
    internal static partial uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);

    [LibraryImport("kernel32.dll")]
    internal static partial IntPtr OpenProcess(uint access, [MarshalAs(UnmanagedType.Bool)] bool inherit, uint processId);

    [LibraryImport("kernel32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static partial bool CloseHandle(IntPtr handle);

    [LibraryImport("kernel32.dll", EntryPoint = "QueryFullProcessImageNameW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static unsafe partial bool QueryFullProcessImageName(IntPtr process, uint flags, char* name, ref uint size);

    [LibraryImport("kernel32.dll", EntryPoint = "GetPrivateProfileStringW", StringMarshalling = StringMarshalling.Utf16)]
    internal static unsafe partial uint GetPrivateProfileString(string section, string key, string def, char* buffer, uint size, string file);

    internal const uint ProcessQueryLimitedInformation = 0x1000;

    internal static unsafe string IniString(string file, string section, string key, string def)
    {
        char* buf = stackalloc char[64];
        uint n = GetPrivateProfileString(section, key, def, buf, 64, file);
        return new string(buf, 0, (int)n);
    }

    internal static unsafe string? ProcessPath(IntPtr hwnd)
    {
        GetWindowThreadProcessId(hwnd, out uint pid);
        IntPtr p = OpenProcess(ProcessQueryLimitedInformation, false, pid);
        if (p == IntPtr.Zero)
        {
            return null;
        }

        try
        {
            char* buf = stackalloc char[1024];
            uint size = 1024;
            return QueryFullProcessImageName(p, 0, buf, ref size) ? new string(buf, 0, (int)size) : null;
        }
        finally
        {
            CloseHandle(p);
        }
    }

    /// <summary>The toggle bit of every key. This thread never receives
    /// keyboard input itself, so GetKeyState(0) first syncs its key state
    /// with the global one (the same trick LockLights uses).</summary>
    internal static unsafe byte[] KeyboardState()
    {
        var state = new byte[256];
        GetKeyState(0);
        fixed (byte* p = state)
        {
            GetKeyboardState(p);
        }

        return state;
    }
}

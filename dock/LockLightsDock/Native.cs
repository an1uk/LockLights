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
    internal static partial uint GetPrivateProfileString(string section, string key, string def, Span<char> buffer, uint size, string file);

    [LibraryImport("kernel32.dll", EntryPoint = "GetPrivateProfileIntW", StringMarshalling = StringMarshalling.Utf16)]
    internal static partial uint GetPrivateProfileInt(string section, string key, int def, string file);

    [LibraryImport("user32.dll", EntryPoint = "GetPropW", StringMarshalling = StringMarshalling.Utf16)]
    internal static partial IntPtr GetProp(IntPtr hwnd, string name);

    [LibraryImport("kernel32.dll", EntryPoint = "LoadLibraryExW", StringMarshalling = StringMarshalling.Utf16)]
    internal static partial IntPtr LoadLibraryEx(string path, IntPtr reserved, uint flags);

    [LibraryImport("kernel32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static partial bool FreeLibrary(IntPtr module);

    [LibraryImport("kernel32.dll", EntryPoint = "FindResourceExW")]
    internal static partial IntPtr FindResourceEx(IntPtr module, IntPtr type, IntPtr name, ushort language);

    [LibraryImport("kernel32.dll")]
    internal static partial IntPtr LoadResource(IntPtr module, IntPtr resource);

    [LibraryImport("kernel32.dll")]
    internal static partial IntPtr LockResource(IntPtr data);

    [LibraryImport("kernel32.dll")]
    internal static partial uint SizeofResource(IntPtr module, IntPtr resource);

    internal const uint ProcessQueryLimitedInformation = 0x1000;
    internal const uint LoadLibraryAsDatafile = 0x2;
    internal const uint LoadLibraryAsImageResource = 0x20;

    /// <summary>String id from a module's string table in one language, or
    /// null. String tables are blocks of 16 length-prefixed UTF-16 strings;
    /// block n holds ids 16(n-1) to 16n-1.</summary>
    internal static unsafe string? ResourceString(IntPtr module, uint id, ushort language)
    {
        IntPtr res = FindResourceEx(module, 6 /* RT_STRING */, (IntPtr)((id >> 4) + 1), language);
        if (res == IntPtr.Zero)
        {
            return null;
        }

        IntPtr data = LockResource(LoadResource(module, res));
        uint size = SizeofResource(module, res) / 2;
        if (data == IntPtr.Zero)
        {
            return null;
        }

        char* p = (char*)data, end = p + size;
        for (uint k = 0; k < (id & 15) && p < end; k++)
        {
            p += 1 + *p;
        }

        if (p >= end || p + 1 + *p > end || *p == 0)
        {
            return null;
        }

        return new string(p + 1, 0, *p);
    }

    internal static string IniString(string file, string section, string key, string def)
        => IniString(file, section, key, def, 64);

    /// <summary>Reads at most size - 1 characters, as LockLights does
    /// with a buffer of that size.</summary>
    internal static string IniString(string file, string section, string key, string def, int size)
    {
        // Safe code: a stack buffer as a span, pinned by the generated stub.
        Span<char> buf = stackalloc char[size];
        uint n = GetPrivateProfileString(section, key, def, buf, (uint)size, file);
        return new string(buf[..(int)Math.Min(n, (uint)size)]);
    }

    /// <summary>An integer setting, read exactly as LockLights reads it.</summary>
    internal static int IniInt(string file, string section, string key, int def)
        => (int)GetPrivateProfileInt(section, key, def, file);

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

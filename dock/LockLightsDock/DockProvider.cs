using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
using Microsoft.CommandPalette.Extensions;
using Microsoft.CommandPalette.Extensions.Toolkit;
using Windows.Storage.Streams;

namespace LockLightsDock;

/// <summary>Provides one Dock band, "LockLights", with a button per lock
/// that LockLights shows. Nothing polls: a background thread sleeps on the
/// event LockLights sets when a lock, its settings, or LockLights itself
/// starts or stops.</summary>
internal sealed partial class DockProvider : CommandProvider, IDisposable
{
    private const string WindowClass = "LockLightsWnd";
    private const string ChangedEvent = @"Local\LockLights.Changed";

    // Short names (English; translations come from LockLights.exe): the
    // dot beside each already says it's a lock.
    private static readonly (string Key, string Name, int Vk, bool DefShow)[] Locks =
    [
        ("Caps", "Caps", 0x14, true),
        ("Num", "Num", 0x90, true),
        ("Scroll", "Scroll", 0x91, false),
        ("Insert", "Insert", 0x2D, false),
        ("Kana", "Kana", 0x15, false),
    ];

    private readonly WrappedDockItem _band;
    private readonly EventWaitHandle _changed;
    private readonly Thread _watcher;
    private volatile bool _stopping;
    private string _shownKey = string.Empty;
    private ListItem[] _items = [];

    public DockProvider()
    {
        Id = "an1uk.LockLights";
        DisplayName = "LockLights";
        Icon = MakeIcon(0x2EA043, true);
        _band = new WrappedDockItem([], "an1uk.locklights.band", "LockLights") { Icon = Icon };

        // Creating the event is what tells LockLights someone is listening.
        _changed = new EventWaitHandle(false, EventResetMode.AutoReset, ChangedEvent);
        _watcher = new Thread(Watch) { IsBackground = true, Name = "LockLights watcher" };
        _watcher.Start();
    }

    public override ICommandItem[] TopLevelCommands() => [];

    public override ICommandItem[]? GetDockBands() => [_band];

    public new void Dispose()
    {
        _stopping = true;
        _changed.Set();
        _watcher.Join(1000);
        _changed.Dispose();
        base.Dispose();
    }

    private void Watch()
    {
        while (!_stopping)
        {
            try
            {
                Update();
            }
            catch (Exception)
            {
                // Never let a bad read take the extension down; try again
                // on the next change.
            }

            _changed.WaitOne();
            Thread.Sleep(40); // let a burst settle, and an exiting LockLights finish
        }
    }

    private void Update()
    {
        IntPtr hwnd = Native.FindWindow(WindowClass, null);
        if (hwnd == IntPtr.Zero)
        {
            ShowNotRunning();
            return;
        }

        string? exe = Native.ProcessPath(hwnd);
        Strings.Follow(hwnd, exe);
        string ini = IniPath(exe);
        uint shared = ReadColor(ini, "General", "OnColor", 0x2EA043);
        byte[] keys = Native.KeyboardState();

        // Which locks to show, in LockLights' order.
        var shown = new System.Collections.Generic.List<int>();
        for (int i = 0; i < Locks.Length; i++)
        {
            string def = Locks[i].DefShow ? "1" : "0";
            if (Native.IniString(ini, Locks[i].Key, "Show", def) != "0")
            {
                shown.Add(i);
            }
        }

        string key = string.Join(',', shown) + Strings.Key;
        if (key != _shownKey)
        {
            _shownKey = key;
            _items = new ListItem[shown.Count];
            for (int k = 0; k < shown.Count; k++)
            {
                int lockIndex = shown[k];
                _items[k] = new ListItem(new ToggleCommand(lockIndex, Locks[lockIndex].Key)) { Title = Strings.Get(Strings.ShortNameBase + (uint)lockIndex, Locks[lockIndex].Name) };
            }

            _band.Items = _items;
        }

        for (int k = 0; k < shown.Count; k++)
        {
            int i = shown[k];
            bool on = (keys[Locks[i].Vk] & 1) != 0;
            uint color = ReadColor(ini, Locks[i].Key, "OnColor", shared);
            // The state goes in the title: the compact Dock hides subtitles.
            string name = Strings.Get(Strings.ShortNameBase + (uint)i, Locks[i].Name);
            _items[k].Title = Strings.NameAndState(name, on ? Strings.Get(Strings.On, "On") : Strings.Get(Strings.Off, "Off"));
            _items[k].Icon = MakeIcon(on ? color : 0x8A8A8A, on);
        }
    }

    private void ShowNotRunning()
    {
        _shownKey = "-";
        _items = [new ListItem(new StartCommand()) { Title = "LockLights", Subtitle = Strings.Get(Strings.NotRunning, "Not running") }];
        _band.Items = _items;
    }

    /// <summary>LockLights' settings: next to its exe in portable mode,
    /// otherwise %APPDATA%\LockLights.</summary>
    private static string IniPath(string? exe)
    {
        if (exe != null)
        {
            string portable = Path.Combine(Path.GetDirectoryName(exe) ?? string.Empty, "LockLights.ini");
            if (File.Exists(portable))
            {
                return portable;
            }
        }

        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "LockLights", "LockLights.ini");
    }

    private static uint ReadColor(string ini, string section, string key, uint def)
    {
        string s = Native.IniString(ini, section, key, string.Empty);
        return s.Length == 7 && s[0] == '#' && uint.TryParse(s.AsSpan(1), System.Globalization.NumberStyles.HexNumber, null, out uint v) ? v : def;
    }

    private static IconInfo MakeIcon(uint rgb, bool on)
    {
        var stream = new InMemoryRandomAccessStream();
        using (var writer = new DataWriter(stream.GetOutputStreamAt(0)))
        {
            writer.WriteBytes(DotIcon.Png(rgb, on));
            writer.StoreAsync().AsTask().GetAwaiter().GetResult();
            writer.FlushAsync().AsTask().GetAwaiter().GetResult();
            writer.DetachStream();
        }

        var data = new IconData(RandomAccessStreamReference.CreateFromStream(stream));
        return new IconInfo(data, data);
    }

    /// <summary>Asks LockLights to toggle a lock, the same as clicking its
    /// tray icon (so "Keep on/off" still applies).</summary>
    private sealed partial class ToggleCommand : InvokableCommand
    {
        private static readonly uint ToggleMessage = Native.RegisterWindowMessage("LockLights.Toggle");
        private readonly int _lock;

        public ToggleCommand(int lockIndex, string key)
        {
            _lock = lockIndex;
            Id = "an1uk.locklights.toggle." + key.ToLowerInvariant();
            Name = Strings.Get(Strings.Toggle, "Turn on or off");
        }

        public override ICommandResult Invoke()
        {
            IntPtr hwnd = Native.FindWindow(WindowClass, null);
            if (hwnd != IntPtr.Zero)
            {
                Native.PostMessage(hwnd, ToggleMessage, (nuint)_lock, 0);
            }

            return CommandResult.KeepOpen();
        }
    }

    /// <summary>Starts LockLights from its usual install folder.</summary>
    private sealed partial class StartCommand : InvokableCommand
    {
        public StartCommand()
        {
            Id = "an1uk.locklights.start";
            Name = Strings.Get(Strings.Start, "Start LockLights");
        }

        public override ICommandResult Invoke()
        {
            string exe = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "LockLights", "LockLights.exe");
            if (File.Exists(exe))
            {
                Process.Start(new ProcessStartInfo(exe) { UseShellExecute = true });
            }

            return CommandResult.KeepOpen();
        }
    }
}

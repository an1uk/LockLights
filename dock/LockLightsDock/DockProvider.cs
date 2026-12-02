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

    // Short names and text labels (English; translations come from
    // LockLights.exe, and the user's own labels from its settings): the dot
    // beside each already says it's a lock.
    private static readonly (string Key, string Name, string Label, int Vk, bool DefShow)[] Locks =
    [
        ("Caps", "Caps", "CAPS", 0x14, true),
        ("Num", "Num", "NUM", 0x90, true),
        ("Scroll", "Scroll", "SCRL", 0x91, false),
        ("Insert", "Insert", "INS", 0x2D, false),
        ("Kana", "Kana", "KANA", 0x15, false),
    ];

    private readonly WrappedDockItem _band;
    private readonly EventWaitHandle _changed;
    private readonly Thread _watcher;
    private volatile bool _stopping;
    private string _shownKey = string.Empty;
    private ListItem[] _items = [];
    private LockItem[] _locks = [];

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
        // Parsed as LockLights parses it (GetPrivateProfileInt), so odd
        // hand-edited values mean the same thing in both.
        bool labels = Native.IniInt(ini, "General", "TextLabels", 1) != 0;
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
            _locks = new LockItem[shown.Count];
            for (int k = 0; k < shown.Count; k++)
            {
                int lockIndex = shown[k];
                _locks[k] = new LockItem(new ToggleCommand(lockIndex, Locks[lockIndex].Key));
            }

            _items = _locks;
            _band.Items = _items;
        }

        for (int k = 0; k < shown.Count; k++)
        {
            int i = shown[k];
            bool on = (keys[Locks[i].Vk] & 1) != 0;
            uint color = ReadColor(ini, Locks[i].Key, "OnColor", shared);
            // The title is the text label, as on the taskbar (none with
            // labels off: the dot alone); the lit or grey dot shows the
            // state. The full state ("Caps On") goes in the subtitle, which
            // the compact Dock hides but screen readers can still reach.
            string label = TidyLabel(Native.IniString(ini, Locks[i].Key, "Label", string.Empty, LabelChars + 1));
            if (label.Length == 0)
            {
                label = Strings.Get(Strings.TextLabelBase + (uint)i, Locks[i].Label);
            }

            string name = Strings.Get(Strings.ShortNameBase + (uint)i, Locks[i].Name);
            _locks[k].Title = labels ? label : string.Empty;
            _locks[k].Subtitle = Strings.NameAndState(name, on ? Strings.Get(Strings.On, "On") : Strings.Get(Strings.Off, "Off"));
            _locks[k].Icon = MakeIcon(on ? color : 0x8A8A8A, on);
        }
    }

    private void ShowNotRunning()
    {
        _shownKey = "-";
        _locks = [];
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

    /// <summary>The longest text label, as in LockLights.</summary>
    private const int LabelChars = 8;

    /// <summary>A label tidied exactly as LockLights tidies it: no half
    /// surrogate pair left where it was cut, spaces and tabs trimmed, and
    /// nothing visible (only spaces or zero-width marks) means the
    /// default (empty).</summary>
    private static string TidyLabel(string s)
    {
        if (s.Length > LabelChars)
        {
            s = s[..LabelChars];
        }

        if (s.Length > 0 && char.IsHighSurrogate(s[^1]))
        {
            s = s[..^1];
        }

        s = s.Trim(' ', '\t');
        foreach (char c in s)
        {
            if (!Invisible(c))
            {
                return s;
            }
        }

        return string.Empty;
    }

    private static bool Invisible(char c) =>
        (int)c is 0x20 or 0x09 or 0xA0 or 0xAD or 0x34F or 0x180E or 0x3000 or 0xFEFF
        or (>= 0x2000 and <= 0x200F) or (>= 0x2028 and <= 0x202F)
        or (>= 0x205F and <= 0x206F) or (>= 0xFE00 and <= 0xFE0F);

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

    /// <summary>A lock's button. Its title may be empty (text labels off),
    /// which the toolkit would otherwise replace with the command's name
    /// ("Turn on or off").</summary>
    private sealed partial class LockItem(ICommand command) : ListItem(command)
    {
        private string _title = string.Empty;

        public override string Title
        {
            get => _title;
            set
            {
                if (_title != value)
                {
                    _title = value;
                    OnPropertyChanged();
                }
            }
        }
    }

    /// <summary>Asks LockLights to toggle a lock. Like a click on its tray
    /// icon, it does nothing while "Keep on/off" holds that lock.</summary>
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

// LockLights Dock: an optional PowerToys Command Palette extension that
// shows LockLights' lock indicators as a band in the Command Palette Dock.
// Command Palette starts this process through COM only while the extension
// is installed and enabled; otherwise it never runs.

using System;
using System.Threading;
using Microsoft.CommandPalette.Extensions;
using Shmuelie.WinRTServer.CsWinRT; // RegisterClass

namespace LockLightsDock;

public static class Program
{
    [MTAThread]
    public static void Main(string[] args)
    {
        if (args.Length == 0 || args[0] != "-RegisterProcessAsComServer")
        {
            return; // only Command Palette starts this
        }

        global::Shmuelie.WinRTServer.ComServer server = new();
        using var disposed = new ManualResetEvent(false);
        var extension = new LockLightsDockExtension(disposed);
        server.RegisterClass<LockLightsDockExtension, IExtension>(() => extension);
        server.Start();
        disposed.WaitOne();
        server.Stop();
        server.UnsafeDispose();
    }
}

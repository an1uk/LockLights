# Attach to a running LockLights process in the current desktop. -SignIn
# additionally measures Windows session logon to process creation.
param(
    [Parameter(Mandatory)] [int]$ProcessId,
    [ValidateRange(1, 600)] [int]$Seconds = 60,
    [switch]$SignIn
)
$ErrorActionPreference = 'Stop'
if (!('LockLightsProbe' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class LockLightsProbe {
    [DllImport("user32", CharSet=CharSet.Unicode)]
    static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
    [DllImport("user32")]
    static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32", CharSet=CharSet.Unicode)]
    static extern IntPtr GetProp(IntPtr window, string name);

    public static long FirstTrayMs(uint pid) {
        IntPtr wnd = IntPtr.Zero;
        while ((wnd = FindWindowEx(IntPtr.Zero, wnd, null, "LockLights")) != IntPtr.Zero) {
            uint owner;
            GetWindowThreadProcessId(wnd, out owner);
            if (owner == pid) {
                long value = GetProp(wnd, "LockLights.FirstTrayMsPlusOne").ToInt64();
                if (value > 0) return value - 1;
            }
        }
        return -1;
    }

    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    struct WtsInfo {
        public int State, SessionId, IncomingBytes, OutgoingBytes, IncomingFrames, OutgoingFrames,
                   IncomingCompressedBytes, OutgoingCompressedBytes;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=32)] public string Station;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=17)] public string Domain;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=21)] public string User;
        public long Connect, Disconnect, LastInput, Logon, Current;
    }
    [DllImport("wtsapi32", CharSet=CharSet.Unicode)]
    static extern bool WTSQuerySessionInformation(IntPtr server, int sessionId, int infoClass,
                                                   out IntPtr buffer, out uint bytes);
    [DllImport("wtsapi32")] static extern void WTSFreeMemory(IntPtr buffer);
    public static long LogonTime(int sessionId) {
        IntPtr buffer;
        uint bytes;
        if (!WTSQuerySessionInformation(IntPtr.Zero, sessionId, 24, out buffer, out bytes)) return 0;
        try {
            if (bytes < Marshal.SizeOf(typeof(WtsInfo))) return 0;
            return ((WtsInfo)Marshal.PtrToStructure(buffer, typeof(WtsInfo))).Logon;
        } finally { WTSFreeMemory(buffer); }
    }
}
'@
}
$target = Get-Process -Id $ProcessId
if ($target.ProcessName -ne 'LockLights') { throw 'Select a running LockLights process.' }
$startUtc = $target.StartTime.ToUniversalTime()
$peakPrivate = $target.PrivateMemorySize64
$peakWorkingSet = $target.WorkingSet64
$cpuStart = $target.TotalProcessorTime
$sample = [Diagnostics.Stopwatch]::StartNew()
while ($sample.Elapsed.TotalSeconds -lt $Seconds) {
    Start-Sleep -Milliseconds 1000
    $target.Refresh()
    if ($target.HasExited) { throw 'LockLights exited during measurement.' }
    $peakPrivate = [Math]::Max($peakPrivate, $target.PrivateMemorySize64)
    $peakWorkingSet = [Math]::Max($peakWorkingSet, $target.WorkingSet64)
}
$tray = [LockLightsProbe]::FirstTrayMs($ProcessId)
if ($tray -lt 0) { $tray = $null }
$logonDelay = $null
if ($SignIn) {
    $logon = [LockLightsProbe]::LogonTime($target.SessionId)
    if ($logon -le 0) { throw 'Windows did not return the session logon time.' }
    $logonDelay = [Math]::Round(($startUtc - [DateTime]::FromFileTimeUtc($logon)).TotalMilliseconds)
}
[pscustomobject]@{
    SessionLogonToProcessMs = $logonDelay
    ProcessToFirstTrayMs = $tray
    SampleSeconds = [Math]::Round($sample.Elapsed.TotalSeconds, 2)
    CpuTimeMs = [Math]::Round(($target.TotalProcessorTime - $cpuStart).TotalMilliseconds, 2)
    PrivateBytes = $target.PrivateMemorySize64
    PeakSampledPrivateBytes = $peakPrivate
    WorkingSetBytes = $target.WorkingSet64
    PeakSampledWorkingSetBytes = $peakWorkingSet
}

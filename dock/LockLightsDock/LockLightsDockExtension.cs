using System;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.CommandPalette.Extensions;

namespace LockLightsDock;

[Guid("21E702DB-061C-422A-B675-8DC1B78B0269")]
public sealed partial class LockLightsDockExtension : IExtension, IDisposable
{
    private readonly ManualResetEvent _disposed;
    private readonly DockProvider _provider = new();

    public LockLightsDockExtension(ManualResetEvent disposed) => _disposed = disposed;

    public object? GetProvider(ProviderType providerType) =>
        providerType == ProviderType.Commands ? _provider : null;

    public void Dispose()
    {
        _provider.Dispose();
        _disposed.Set();
    }
}

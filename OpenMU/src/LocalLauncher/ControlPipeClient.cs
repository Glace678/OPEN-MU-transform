// <copyright file="ControlPipeClient.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.LocalLauncher;

using System.IO.Pipes;

/// <summary>
/// Communicates with the current-user-only OpenMU control channel.
/// </summary>
public sealed class ControlPipeClient
{
    private readonly string _pipeName;

    /// <summary>
    /// Initializes a new instance of the <see cref="ControlPipeClient"/> class.
    /// </summary>
    /// <param name="pipeName">The local pipe name.</param>
    public ControlPipeClient(string pipeName)
    {
        this._pipeName = pipeName;
    }

    /// <summary>
    /// Sends one command and returns the JSON response.
    /// </summary>
    /// <param name="command">The command.</param>
    /// <param name="controlToken">The optional per-launch control token.</param>
    /// <param name="timeout">The connection timeout.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The JSON response line.</returns>
    public async Task<string> SendAsync(string command, string? controlToken, TimeSpan timeout, CancellationToken cancellationToken)
    {
        // W2-02 (F5): first line of the conversation is "TOKEN command"; a legacy line without
        // a token is rejected by launcher-started servers (shutdown) or answered for status.
        var line = controlToken is { Length: > 0 } ? controlToken + " " + command : command;
        var response = await this.SendLineAsync(line, timeout, cancellationToken).ConfigureAwait(false);
        if (controlToken is { Length: > 0 } && response.Contains("\"unknown-command\"", StringComparison.Ordinal))
        {
            // Compatibility fallback for pre-token packaged servers that only understand bare commands.
            response = await this.SendLineAsync(command, timeout, cancellationToken).ConfigureAwait(false);
        }

        return response;
    }

    private async Task<string> SendLineAsync(string line, TimeSpan timeout, CancellationToken cancellationToken)
    {
        await using var pipe = new NamedPipeClientStream(".", this._pipeName, PipeDirection.InOut,
            PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly);
        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeoutCts.CancelAfter(timeout);
        await pipe.ConnectAsync(timeoutCts.Token).ConfigureAwait(false);

        await using var writer = new StreamWriter(pipe, new UTF8Encoding(false), 1024, leaveOpen: true) { AutoFlush = true };
        using var reader = new StreamReader(pipe, Encoding.UTF8, false, 1024, leaveOpen: true);
        await writer.WriteLineAsync(line).ConfigureAwait(false);
        return await reader.ReadLineAsync(timeoutCts.Token).ConfigureAwait(false)
               ?? throw new EndOfStreamException("OpenMU 控制通道已关闭，但未返回结果。");
    }
}

// <copyright file="Program.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using MUnique.Client.Library;
using MUnique.OpenMU.Network.Packets;

internal static unsafe class Program
{
    private static readonly ConcurrentDictionary<int, BlockingCollection<byte[]>> Inbox = new();
    private static readonly ConcurrentDictionary<int, byte> AlreadyInWorld = new();
    private static readonly ConcurrentDictionary<int, byte> LostConnections = new();

    [UnmanagedCallersOnly]
    private static void Receive(int id, int count, byte* data)
    {
        if (data != null && count is > 0 and <= 65535 && !AlreadyInWorld.ContainsKey(id) && Inbox.TryGetValue(id, out var q))
        {
            q.Add(new ReadOnlySpan<byte>(data, count).ToArray());
        }
    }

    [UnmanagedCallersOnly]
    private static void Disconnected(int id)
    {
        LostConnections[id] = 1;
        if (Inbox.TryGetValue(id, out var q))
        {
            q.Add(Array.Empty<byte>());
        }
    }

    private static byte[] Wide(string value) =>
        (OperatingSystem.IsWindows() ? Encoding.Unicode : Encoding.UTF32).GetBytes(value + '\0');

    private static byte[] WaitFor(int id, byte code, int sub = -1)
    {
        var timer = Stopwatch.StartNew();
        var seen = new List<string>();
        while (timer.Elapsed < TimeSpan.FromSeconds(10))
        {
            if (!Inbox[id].TryTake(out var packet, TimeSpan.FromSeconds(1)))
                continue;

            if (packet.Length == 0)
            {
                throw new InvalidOperationException("Disconnected waiting for a normal reply.");
            }

            int at = packet[0] is 0xc2 or 0xc4 ? 3 : 2;
            if (packet.Length <= at)
            {
                continue;
            }

            seen.Add(packet[at].ToString("x2") + (packet.Length > at + 1 ? ":" + packet[at + 1].ToString("x2") : ""));
            if ((packet[at] == code || (code == 0x13 && packet[at] == 0x12)) && (sub < 0 || (packet.Length > at + 1 && packet[at + 1] == sub)))
            {
                return packet;
            }
        }

        throw new InvalidOperationException($"Missing normal reply {code:X2}/{sub:X2}; received {string.Join(",", seen)}");
    }

    private static int Enter(int index, string fixturePassword)
    {
        var address = Wide("127.0.0.1");
        var login = Wide($"TidA{index:D4}");
        var password = Wide(fixturePassword);
        var name = Wide($"TideZ{index:D4}");
        var serial = new byte[16];
        int id;
        fixed (byte* host = address)
        {
            var connect = (delegate* unmanaged<IntPtr, int, byte, delegate* unmanaged<int, int, byte*, void>, delegate* unmanaged<int, void>, int>)&ConnectionManager.Connect;
            id = connect((IntPtr)host, 55902, 1, &Receive, &Disconnected);
        }

        if (id < 0)
            throw new InvalidOperationException("Loopback server connection failed.");

        Inbox[id] = new BlockingCollection<byte[]>();
        var begin = (delegate* unmanaged<int, void>)&ConnectionManager.BeginReceive;
        begin(id);
        var hello = WaitFor(id, 0xf1, 0);
        var version = hello.TakeLast(5).ToArray();
        fixed (byte* loginPtr = login)
        fixed (byte* pass = password)
        fixed (byte* v = version)
        fixed (byte* s = serial)
        {
            var submit = (delegate* unmanaged<int, IntPtr, IntPtr, uint, byte*, byte*, void>)&ConnectionManager.SendLogin;
            submit(id, (IntPtr)loginPtr, (IntPtr)pass, (uint)Environment.TickCount, v, s);
        }

        var response = WaitFor(id, 0xf1, 1);
        if (response.Length < 5 || response[4] != 1)
            throw new InvalidOperationException($"Ordinary demo login refused: {response.ElementAtOrDefault(4)}");

        var list = (delegate* unmanaged<int, byte, void>)&ConnectionManager.SendRequestCharacterList;
        Thread.Sleep(65);
        list(id, 0);
        _ = WaitFor(id, 0xf3, 0);
        Thread.Sleep(85);
        fixed (byte* charPtr = name)
        {
            var create = (delegate* unmanaged<int, IntPtr, CharacterClassNumber, void>)&ConnectionManager.SendCreateCharacter;
            create(id, (IntPtr)charPtr, CharacterClassNumber.DarkKnight);
        }

        var created = WaitFor(id, 0xf3, 1);
        if (created.Length < 5 || created[4] != 1)
            throw new InvalidOperationException($"Ordinary demo character creation refused: {created.ElementAtOrDefault(4)}");

        Thread.Sleep(65);
        fixed (byte* charPtr = name)
        {
            var select = (delegate* unmanaged<int, IntPtr, void>)&ConnectionManager.SendSelectCharacter;
            select(id, (IntPtr)charPtr);
        }

        var world = WaitFor(id, 0xf3, 3);
        var quotes = WaitFor(id, 0xfa, 1);
        var ready = (delegate* unmanaged<int, void>)&ConnectionManager.SendClientReadyAfterMapChange;
        ready(id);
        var npc = WaitFor(id, 0x13);
        Console.WriteLine($"SOLO_TIDES_CLIENT_ENTERED ordinary={index + 1} startupBytes={world.Length} quoteBytes={quotes.Length} npcBytes={npc.Length}");
        AlreadyInWorld[id] = 1;
        return id;
    }

    private static void Main(string[] args)
    {
        var count = args.Length > 0 ? int.Parse(args[0]) : 10;
        ArgumentOutOfRangeException.ThrowIfLessThan(count, 1);
        ArgumentOutOfRangeException.ThrowIfGreaterThan(count, 500);
        var fixturePassword = Environment.GetEnvironmentVariable("MU_ISOLATED_FIXTURE_PASSWORD");
        if (fixturePassword is null || fixturePassword.Length != 10 || !fixturePassword.All(char.IsAsciiHexDigit))
        {
            throw new InvalidOperationException("The identical, newly generated, 10-hex-character fixture-only password is required.");
        }

        var handles = new List<int>(count);
        var joining = Stopwatch.StartNew();
        try
        {
            // Finish the normal character creation flow before starting another login. Earlier clients remain connected.
            for (var index = 0; index < count; index++)
            {
                handles.Add(Enter(index, fixturePassword));
                if (!LostConnections.IsEmpty)
                {
                    throw new InvalidOperationException("A client disconnected before the full world roster was reached.");
                }
            }

            Console.WriteLine($"SOLO_TIDES_ACTIVE_CLIENTS {handles.Count} joinMs={joining.ElapsedMilliseconds}");
            var holding = Stopwatch.StartNew();
            var hold = TimeSpan.FromSeconds(count >= 100 ? 35 : 7);
            do
            {
                if (!LostConnections.IsEmpty)
                {
                    throw new InvalidOperationException("A client disconnected during the full roster hold.");
                }

                Thread.Sleep(100);
            }
            while (holding.Elapsed < hold);

            if (!LostConnections.IsEmpty)
            {
                throw new InvalidOperationException("A client disconnected during the full roster hold.");
            }

            Console.WriteLine($"SOLO_TIDES_HELD_CLIENTS {handles.Count} holdMs={holding.ElapsedMilliseconds}");
        }
        finally
        {
            var disconnect = (delegate* unmanaged<int, void>)&ConnectionManager.Disconnect;
            foreach (var handle in Inbox.Keys)
                disconnect(handle);
        }
    }
}

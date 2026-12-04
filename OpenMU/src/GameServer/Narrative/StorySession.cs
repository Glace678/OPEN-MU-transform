// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameServer.Narrative;

using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Ephemeral connection/character capability and fixed-size battle accumulator. No DB or model work on the combat path.</summary>
internal sealed class StorySession
{
    private static readonly ConditionalWeakTable<Player, StorySession> Slots = new();
    private readonly object _sync = new();
    private Guid _hero;
    private int _kills;
    private string? _boss;
    private int _bossAt;
    private Guid _epoch;
    private CancellationTokenSource? _active;
    private uint _lastId;
    private long _lastStart;
    private long _lastHit, _lastCue;
    private bool _armed, _audience;
    private long _lastStage = long.MinValue / 2, _lastHeard = long.MinValue / 2;
    internal string Scope { get; set; } = "family";
    internal int Slot { get; set; }
    internal bool Online { get; set; }
    internal bool Enabled { get; private set; }

    internal static StorySession For(Player p) => Slots.GetValue(p, _ => new());
    internal static bool Find(Player p, out StorySession? s) => Slots.TryGetValue(p, out s);

    internal void Select(Guid hero, string scope, int slot)
    {
        lock (this._sync)
        {
            if (this._hero != hero || this.Scope != scope || this.Slot != slot || !this.Enabled)
            {
                this._kills = 0; this._boss = null; this._bossAt = 0; this._epoch = Guid.NewGuid(); this.Online = false; this._audience = false;
            }
            this._hero = hero; this.Scope = scope; this.Slot = slot; this.Enabled = true;
        }
    }

    internal void Reset(bool leave)
    {
        lock (this._sync)
        {
            this._active?.Cancel();
            this._active = null;
            if (leave) { this._audience = false; this.Enabled = false; this.Online = false; this._kills = 0; this._boss = null; this._hero = default; }
        }
    }

    internal bool Hears(Guid hero) { lock (this._sync) return this.Enabled && this._audience && hero == this._hero && this.Scope != "family"; }
    internal void SetAudience(bool on) { lock (this._sync) this._audience = on; }
    internal bool TryStage(Guid hero, bool receive)
    {
        lock (this._sync)
        {
            if (!this.Enabled || !this._audience || hero != this._hero || this.Scope == "family") return false;
            var now = Environment.TickCount64;
            ref long last = ref (receive ? ref this._lastHeard : ref this._lastStage);
            if (now - last < (receive ? 8000 : 30000)) return false;
            last = now;
            return true;
        }
    }

    internal bool Kill(Guid who, string? boss)
    {
        lock (this._sync)
        {
            if (!this.Enabled || this._hero != who) return false;
            if (this._kills < int.MaxValue) this._kills++;
            if (boss != null) { this._boss = boss; this._bossAt = this._kills; }
            this._lastHit = Environment.TickCount64;
            if (this._armed || this._lastHit - this._lastCue < 30000 || (boss == null && this._kills % 3 != 0)) return false;
            this._armed = true;
            return true;
        }
    }

    internal bool Quiet { get { lock (this._sync) return Environment.TickCount64 - this._lastHit >= 2800; } }

    internal CancellationTokenSource? BeginCue(Guid hero, out uint id)
    {
        lock (this._sync)
        {
            id = this._lastId;
            if (id == 0 || this._hero != hero || !this.Enabled || this._active != null || !this.Quiet) return null;
            this._lastCue = Environment.TickCount64;
            return this._active = new();
        }
    }

    internal void Disarm() { lock (this._sync) this._armed = false; }

    internal CombatSample Sample()
    {
        lock (this._sync) return new(this._kills, this._boss, this._epoch, this._bossAt);
    }

    internal CancellationTokenSource? TryBegin(uint id, bool immediate)
    {
        lock (this._sync)
        {
            if (this._lastId != 0 && unchecked((int)(id - this._lastId)) <= 0) return null;
            var now = Environment.TickCount64;
            if (!immediate && now - this._lastStart < 200) return null;
            this._lastId = id; this._lastStart = now;
            this._active?.Cancel();
            return this._active = new();
        }
    }

    internal void Finish(CancellationTokenSource request)
    {
        lock (this._sync)
        {
            if (ReferenceEquals(this._active, request)) this._active = null;
            request.Dispose();
        }
    }
}

// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 维护在线玩家叙事状态与有界战斗记录。
// Battle、Sample
// 由事件插件写入并由 StoryCapture 获取快照。
// 锁内更新击杀计数、游标和接触窗口。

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
    private readonly CombatMark?[] _marks = new CombatMark?[24];
    private readonly (int Id, int Count, bool Hostile)[] _contacts = new (int,int,bool)[8];
    private int _sequence, _head, _covered, _contactHead;
    private long _lastInterjection = long.MinValue / 2;
    internal string? Language { get; set; }
    internal bool NativePanel { get; set; }
    private Guid _epoch;
    private CancellationTokenSource? _active;
    private CancellationTokenSource _lifecycle = new();
    private uint _lastId;
    private long _lastStart;
    private long _lastHit, _lastCue;
    private bool _armed, _audience;
    private long _lastStage = long.MinValue / 2, _lastHeard = long.MinValue / 2;
    internal string Scope { get; set; } = "family";
    internal int Slot { get; set; }
    internal bool Online { get; set; }
    internal bool Enabled { get; private set; }
    internal CancellationToken LifecycleToken { get { lock (this._sync) return this._lifecycle.Token; } }

    internal static StorySession For(Player p) => Slots.GetValue(p, _ => new());
    internal static bool Find(Player p, out StorySession? s) => Slots.TryGetValue(p, out s);

    internal void Select(Guid hero, string scope, int slot)
    {
        lock (this._sync)
        {
            if (this._hero != hero || this.Scope != scope || this.Slot != slot || !this.Enabled)
            {
                this.ClearBattle(); this._epoch = Guid.NewGuid(); this.Online = false; this._audience = false;
            }
            this._hero = hero; this.Scope = scope; this.Slot = slot; this.Enabled = true;
        }
    }

    internal void Reset(bool leave)
    {
        CancellationTokenSource previous;
        lock (this._sync)
        {
            this._active?.Cancel();
            this._active = null;
            previous = this._lifecycle;
            this._lifecycle = new();
            if (leave)
            {
                this._audience = false;
                this.Enabled = false;
                this.Online = false;
                this.ClearBattle();
                this._hero = default;
                this.Language = null;
                this.NativePanel = false;
            }
        }

        previous.Cancel();
    }

    internal bool Hears(Guid hero) { lock (this._sync) return this.Enabled && this._audience && hero == this._hero
        && this.Scope != "family"; }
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

    private void ClearBattle()
    {
        this._kills = this._sequence = this._head = this._covered = this._contactHead = 0;
        Array.Clear(this._marks); Array.Clear(this._contacts);
    }

    internal bool Battle(Guid who,int id,string site,bool won,bool strong)
    {
        lock (this._sync)
        {
            if (!this.Enabled || this._hero != who) return false;
            if (won && this._kills < int.MaxValue) this._kills++;
            int i=0;
            while (i<this._contacts.Length && (this._contacts[i].Id!=id || this._contacts[i].Count==0)) i++;
            if (i == this._contacts.Length) { i=this._contactHead++ & 7; this._contacts[i]=(id,0,false); }
            var c = this._contacts[i];
            var count = c.Count >= 180 ? 1 : c.Count + 1;
            var mark = GetCombatMark(won, strong, c.Hostile, count);
            this._contacts[i] = (id,count,mark is CombatMarkKind.Defeat or CombatMarkKind.HostileClash);
            if (mark is { } m)
            {
                this._marks[this._head] = new(++this._sequence,id,site,m,strong);
                this._head = (this._head+1)%this._marks.Length;
                this._covered = Math.Min(this._marks.Length,this._covered+1);
            }

            this._lastHit = Environment.TickCount64;
            if (this._armed || this._lastHit-this._lastCue < 30000 || (mark == null
                && this._kills%3 != 0)) return false;
            return this._armed = true;
        }
    }

    internal bool MayInterject()
    {
        lock (this._sync)
        {
            var now=Environment.TickCount64;
            if (now-this._lastInterjection<14000) return false;
            this._lastInterjection=now;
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
        lock (this._sync)
        {
            var marks = new CombatMark[this._covered];
            var start = (this._head - this._covered + this._marks.Length) % this._marks.Length;
            for (var i = 0; i < marks.Length; i++) marks[i] = this._marks[(start+i)%this._marks.Length]!;
            return new(this._kills,Epoch:this._epoch,Marks:marks);
        }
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

    private static CombatMarkKind? GetCombatMark(bool won, bool strong, bool hostile, int contacts)
    {
        if (!won)
        {
            return CombatMarkKind.Defeat;
        }

        if (strong || hostile)
        {
            return CombatMarkKind.Victory;
        }

        return contacts % 6 == 0 ? CombatMarkKind.HostileClash : null;
    }
}

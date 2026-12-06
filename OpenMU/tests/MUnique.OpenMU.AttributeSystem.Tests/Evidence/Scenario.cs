// 同一份角色场景编译两次。只有类型所在程序集以及候选版本新增的作用域不同。
#if LEGACY
extern alias legacy;
using Game = legacy::MUnique.OpenMU.AttributeSystem;
namespace AttributeProof.Legacy;
#else
extern alias candidate;
using Game = candidate::MUnique.OpenMU.AttributeSystem;
namespace AttributeProof.Current;
#endif

using System.Runtime.CompilerServices;

internal sealed class Scenario
{
    private const int RootCount = 6;
    private const int EquipmentSlots = 12;
    private readonly Game.AttributeDefinition[] _keys;
    private readonly Game.AttributeDefinition[] _mix;
    private readonly Game.SimpleElement?[] _equipment = new Game.SimpleElement?[EquipmentSlots];
    private readonly int[] _targets = new int[EquipmentSlots];
    private Game.AttributeSystem _system = null!;

    internal Scenario()
    {
        this._keys = Enumerable.Range(0, 13).Select(Key).ToArray();
        this._keys[11].MaximumValue = 113.75f;
        this._mix = Enumerable.Range(0, 64).Select(i => this._keys[(i * 17) % this._keys.Length]).ToArray();
        this.Build(25.5f);
    }

    internal (int Evaluations, int Events, float Value) ObserveCascade()
    {
        var final = this._system.GetComposableAttribute(this._keys[^1])!;
        var probe = new CountingContribution();
        final.AddElement(probe);
        var events = 0;
        final.ValueChanged += (_, _) =>
        {
            _ = final.Value;
            events++;
        };
        _ = final.Value;
        probe.Evaluations = 0;
        using (this.Begin())
        {
            for (var i = 0; i < RootCount; i++)
            {
                this._system[this._keys[i]] = 158.25f + i;
            }
        }

        return (probe.Evaluations, events, final.Value);
    }

    internal static uint[] FormulaCorners()
    {
        float[][] vectors = [[16_777_216, 1, -16_777_216], [-0f], [], [2.75f, -1.25f], [-1, 0.5f]];
        var bits = new List<uint>();
        foreach (var values in vectors)
        {
            var inputs = values.Select(x => new Game.ConstantElement(x)).ToArray();
            foreach (var operation in Enum.GetValues<Game.InputOperator>())
            {
                var edge = new Game.AttributeRelationshipElement(inputs, new Game.ConstantElement(0.75f), operation);
                bits.Add(BitConverter.SingleToUInt32Bits(edge.Value));
            }
        }

        return bits.ToArray();
    }

    internal static void VerifyBoundedFallback()
    {
        // Exhaust the process-wide registry only after the dense-slot workload and diagnostics have finished.
        var system = new Game.AttributeSystem([], [], []);
        for (var i = 0; i < 1500; i++)
        {
            var id = new Guid(i + 9000, 0, 0, new byte[8]);
            var key = new Game.AttributeDefinition(id, "dynamic", "");
            var alias = new Game.AttributeDefinition(id, "alias", "");
            system.AddElement(new Game.ConstantElement(i + 1), key);
            if (system[alias] != i + 1)
            {
                throw new InvalidOperationException($"Lost custom key or GUID alias {i}.");
            }
        }
    }

    internal float Read(int index) => this._system[this._keys[index]];

    internal IDisposable? Begin()
    {
#if LEGACY
        return null;
#else
        return this._system.BeginUpdate();
#endif
    }

    internal void Apply(int code, int slot, int index, float value)
    {
        if (code == 0)
        {
            this.Build(value);
            return;
        }

        switch (code % 7)
        {
            case 0:
            case 1:
                this._system[this._keys[index % RootCount]] = value;
                break;
            case 2:
            case 3:
                this.Equip(slot, index, code, value);
                break;
            case 4:
                this.Remove(slot);
                break;
            case 5:
                if (this._equipment[slot] is { } aura)
                {
                    aura.Value = ModValue(aura.AggregateType, value);
                }

                break;
            default:
                this._system[this._keys[index % RootCount]] = value + 0.25f;
                this._system[this._keys[(index + 1) % RootCount]] = value - 0.125f;
                break;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    internal double ReadMixed(int count)
    {
        var system = this._system;
        var mix = this._mix;
        double checksum = 0;
        for (var i = 0; i < count; i++)
        {
            checksum += system.GetValueOfAttribute(mix[i & 63]);
        }

        return checksum;
    }

    private static Game.AttributeDefinition Key(int index)
        => new(new Guid(index + 4800, 0, 0, new byte[8]), $"benchmark-{index}", "");

    private static float ModValue(Game.AggregateType type, float value)
        => type == Game.AggregateType.Multiplicate ? 0.375f + (Math.Abs(value) % 2) : value;

    private void Build(float seed)
    {
        var stats = this._keys.Take(RootCount).Select((key, i) => new Game.StatAttribute(key, seed + i));
        var bases = this._keys.Skip(RootCount).Select((key, i) => new Game.ConstValueAttribute(0.625f * i, key));
        int[][] parents = [[0, 1, 2], [2, 3, 4, 5], [6, 7], [7, 6], [8, 9], [9, 8], [10, 11]];
        var edges = new List<Game.AttributeRelationship>();
        for (var i = 0; i < parents.Length; i++)
        {
            foreach (var parent in parents[i])
            {
                var operand = (0.37f + i) / (2 + parent);
                edges.Add(new Game.AttributeRelationship(this._keys[RootCount + i], operand, this._keys[parent]));
            }
        }

        edges.Add(new Game.AttributeRelationship(this._keys[10], this._keys[4], this._keys[2]));
        this._system = new Game.AttributeSystem(stats, bases, edges);
        Array.Clear(this._equipment);
    }

    private void Equip(int slot, int index, int code, float value)
    {
        this.Remove(slot);
        var target = RootCount + (index % (this._keys.Length - RootCount));
        var type = (Game.AggregateType)(code & 3);
        var element = new Game.SimpleElement(ModValue(type, value), type);
        this._targets[slot] = target;
        this._equipment[slot] = element;
        this._system.AddElement(element, this._keys[target]);
    }

    private void Remove(int slot)
    {
        if (this._equipment[slot] is { } previous)
        {
            this._system.RemoveElement(previous, this._keys[this._targets[slot]]);
            this._equipment[slot] = null;
        }
    }

    private sealed class CountingContribution : Game.IElement
    {
        public event EventHandler? ValueChanged { add { } remove { } }
        public int Evaluations { get; set; }
        public float Value => 0;
        public Game.AggregateType AggregateType
        {
            get
            {
                this.Evaluations++;
                return Game.AggregateType.AddRaw;
            }
        }
    }
}

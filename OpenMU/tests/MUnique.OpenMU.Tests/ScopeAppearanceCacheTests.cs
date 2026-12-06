// Cross-format oracle: poison the destination, mutate one appearance, compare every byte with uncached serialization.
namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameServer.RemoteView;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

[TestFixture]
public sealed class ScopeAppearanceCacheTests
{
    [Test]
    public void AllSlotsLevelsWingsMountsAndRingsStayFresh()
    {
        foreach (var serializer in Formats())
        {
            var data = new Appearance();
            for (byte slot = 0; slot < InventoryConstants.EquippableSlotsCount; slot++)
            {
                for (byte level = 0; level <= 15; level++)
                {
                    var item = new Basic.ItemAppearance
                    {
                        ItemSlot = slot, Level = level,
                        Definition = new Basic.ItemDefinition
                        {
                            Group = (byte)(slot % 16), Number = (short)(1 + level),
                        },
                    };
                    data.Items.Add(item);
                    data.Changed();
                    Check(serializer, data);
                    data.Items.Clear();
                    data.Changed();
                    Check(serializer, data);
                }
            }

            foreach (short wing in new short[] { 0, 3, 30, 36, 39, 42, 49, 130, 135 })
            {
                foreach (short pet in new short[] { 0, 3, 4, 37, 64, 65, 80, 106, 123 })
                {
                    data.Items.Clear();
                    data.Add(InventoryConstants.WingsSlot, 12, wing);
                    data.Add(InventoryConstants.PetSlot, 13, pet);
                    data.Add(InventoryConstants.Ring1Slot, 13, 10);
                    data.Add(InventoryConstants.Ring2Slot, 13, 39);
                    data.Changed();
                    Check(serializer, data);
                }
            }
        }
    }

    [Test]
    public async Task RealInventoryEquipAndRemoveInvalidateAllWarmedFormatsAsync()
    {
        var scene = new ScopeFanoutScene();
        var (player, _) = await scene.PlayerAsync(new(15, 40));
        var inventory = player.Inventory!;
        var formats = Formats();
        var data = player.AppearanceData;
        var events = 0;
        data.AppearanceChanged += (_, _) => events++;
        for (byte slot = 0; slot < InventoryConstants.EquippableSlotsCount; slot++)
        {
            foreach (var format in formats)
            {
                Check(format, data);
            }

            var item = new Basic.Item
            {
                Level = 15, Durability = 100,
                Definition = new Basic.ItemDefinition { Group = 2, Number = 3, Height = 1, Width = 1 },
            };
            Assert.That(await inventory.AddItemAsync(slot, item), Is.True);
            foreach (var format in formats)
            {
                Check(format, data);
            }

            await inventory.RemoveItemAsync(item);
            foreach (var format in formats)
            {
                Check(format, data);
            }
        }

        Assert.That(events, Is.GreaterThanOrEqualTo(2 * InventoryConstants.EquippableSlotsCount));
    }

    [Test]
    public void BothTransformationRingSlotsKeepFreshForEveryPair()
    {
        short[] ids = [10, 39, 40, 41, 42, 68, 76, 122];
        foreach (var format in Formats())
        {
            var data = new Appearance();
            foreach (short left in ids)
            {
                foreach (short right in ids)
                {
                    data.Items.Clear();
                    data.Add(InventoryConstants.Ring1Slot, 13, left);
                    data.Add(InventoryConstants.Ring2Slot, 13, right);
                    data.Changed();
                    Check(format, data);
                }
            }
        }
    }

    [Test]
    public void FortyConcurrentReadersEncodeOnlyOncePerGeneration()
    {
        foreach (var serializer in Formats())
        {
            var data = new Appearance();
            var first = new byte[serializer.NeededSpace];
            serializer.WriteAppearanceData(first, data, true);
            int coldReads = data.Reads;
            Parallel.For(0, 40, _ =>
            {
                var result = new byte[first.Length];
                serializer.WriteAppearanceData(result, data, true);
                Assert.That(result, Is.EqualTo(first));
            });
            Assert.That(data.Reads, Is.EqualTo(coldReads));
            data.Add(0, 1, 6);
            data.Changed();
            Check(serializer, data);
            Assert.That(data.Reads, Is.GreaterThan(coldReads));
        }
    }

    [Test]
    public async Task InvalidationCannotLoseARaceWithTheColdEncoderAsync()
    {
        foreach (var format in Formats())
        {
            var data = new Appearance();
            data.Add(0, 1, 1);
            using var readOld = new System.Threading.ManualResetEventSlim();
            using var changing = new System.Threading.ManualResetEventSlim();
            using var resume = new System.Threading.ManualResetEventSlim();
            int first = 0;
            data.ReadHook = () =>
            {
                var snapshot = data.Items.ToArray();
                if (System.Threading.Interlocked.Exchange(ref first, 1) == 0)
                {
                    readOld.Set();
                    Assert.That(resume.Wait(TimeSpan.FromSeconds(10)), Is.True);
                }

                return snapshot;
            };

            var old = new byte[format.NeededSpace];
            var encoder = Task.Run(() => format.WriteAppearanceData(old, data, true));
            Assert.That(readOld.Wait(TimeSpan.FromSeconds(10)), Is.True);
            var change = Task.Run(() =>
            {
                data.Items.Clear();
                data.Add(0, 1, 7);
                changing.Set();
                data.Changed();
            });
            Assert.That(changing.Wait(TimeSpan.FromSeconds(10)), Is.True);
            resume.Set();
            await Task.WhenAll(encoder, change);
            data.ReadHook = null;
            Check(format, data);
        }
    }

    private static IAppearanceSerializer[] Formats()
        => [new AppearanceSerializer(), new AppearanceSerializerExtended(), new AppearanceSerializer075(),
            new AppearanceSerializer095()];

    private static void Check(IAppearanceSerializer serializer, IAppearanceData data)
    {
        var expected = new byte[serializer.NeededSpace];
        var result = Enumerable.Repeat((byte)0xA7, expected.Length + 2).ToArray();
        serializer.WriteAppearanceData(expected, data, false);
        serializer.WriteAppearanceData(result.AsSpan(1), data, true);
        Assert.That(result[1..^1], Is.EqualTo(expected));
        Assert.That(result[0], Is.EqualTo(0xA7));
        Assert.That(result[^1], Is.EqualTo(0xA7));
    }

    private sealed class Appearance : IAppearanceData
    {
        internal List<ItemAppearance> Items { get; } = [];

        internal int Reads;

        internal Func<IEnumerable<ItemAppearance>>? ReadHook;

        public event EventHandler? AppearanceChanged;

        public CharacterClass? CharacterClass { get; } = new Basic.CharacterClass { Number = 4 };

        public CharacterStatus CharacterStatus => CharacterStatus.GameMaster;

        public CharacterPose Pose => default;

        public bool FullAncientSetEquipped => this.Items.Count > 2;

        public IEnumerable<ItemAppearance> EquippedItems
        {
            get
            {
                System.Threading.Interlocked.Increment(ref this.Reads);
                return this.ReadHook?.Invoke() ?? this.Items;
            }
        }

        internal void Changed() => this.AppearanceChanged?.Invoke(this, EventArgs.Empty);

        internal void Add(byte slot, byte group, short number)
            => this.Items.Add(new Basic.ItemAppearance
            {
                ItemSlot = slot, Level = 15, Definition = new Basic.ItemDefinition { Group = group, Number = number },
            });
    }
}

// 职责：通过正式合成入口注入确定性材料变化与故障。
// 入口：ItemCraftAction / 事务回归；不变量：不替代计费、物品放置或保存。
namespace MUnique.OpenMU.Tests.Economy;

using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.ItemCrafting;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.Views.NPC;

public class SyntheticRecipe : BaseItemCraftingHandler
{
    internal const byte Number = 19;
    internal const int Fee = 40;

    internal static async Task OpenAsync(Player player)
    {
        var recipe = new ItemCrafting { Number = Number, ItemCraftingHandlerClassName = typeof(SyntheticRecipe)
            .AssemblyQualifiedName! };
        var npc = new Mock<MonsterDefinition>();
        npc.SetupGet(n => n.ItemCraftings).Returns(new List<ItemCrafting> { recipe });
        npc.Object.NpcWindow = NpcWindow.ChaosMachine;
        player.OpenedNpc = new NonPlayerCharacter(null!, npc.Object, null!);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);
    }

    public override CraftingResult? TryGetRequiredItems(Player player, out IList<CraftingRequiredItemLink> items,
        out byte rate)
    {
        items = [];
        rate = 100;
        if (player.TemporaryStorage?.GetItem(0) is not { } gear)
        {
            return CraftingResult.LackingMixItems;
        }

        items.Add(Link(gear, MixResult.StaysAsIs));
        if (player.TemporaryStorage.GetItem(3) is { } material)
        {
            items.Add(Link(material, MixResult.Disappear));
        }

        return null;
    }

    protected override int GetPrice(byte rate, IList<CraftingRequiredItemLink> required) => Fee;

    protected override ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
        IList<CraftingRequiredItemLink> required, Player player, byte mode, byte rate)
    {
        var item = required[0].Items.Single();
        var original = item.ItemOptions.Single();
        item.Level = (byte)((item.Level + 1) % 16);
        item.Durability = 21;
        item.SocketCount = 3;
        original.Level = 4;
        original.Index = 2;
        if (mode == 0)
        {
            return ValueTask.FromResult<List<Item>>([item]);
        }

        item.ItemOptions.Remove(original);
        item.ItemOptions.Add(CreateMixEntity<ItemOptionLink>(player));
        if (mode == 1)
        {
            return ValueTask.FromResult<List<Item>>([]);
        }

        if (mode == 4)
        {
            _ = CreateMixEntity<Item>(player);
            _ = CreateMixEntity<ItemOptionLink>(player);
            throw new InvalidOperationException("Recipe failed after allocation.");
        }

        var def = new ItemDefinition { Width = (byte)(mode == 2 ? 9 : 1), Height = 1 };
        return ValueTask.FromResult<List<Item>>([EconomyFixture.NewItem(player, def)]);
    }

    private static CraftingRequiredItemLink Link(Item item, MixResult result)
        => new([item], new ItemCraftingRequiredItem { SuccessResult = result, FailResult = result });
}

// <copyright file="Storage.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.Persistence;

using MUnique.OpenMU.DataModel.Configuration.Items;

/// <summary>
/// This class wraps the access to the IItemStorage of an character.
/// </summary>
public class Storage : IStorage
{
    private readonly bool[,] _usedSlots;

    private readonly int _rows;
    private readonly int _slotOffset;

    private readonly int _boxOffset;

    private readonly object _moneyLock = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="Storage"/> class.
    /// </summary>
    /// <param name="numberOfSlots">The number of slots.</param>
    /// <param name="itemStorage">The item storage.</param>
    public Storage(int numberOfSlots, ItemStorage itemStorage)
        : this(numberOfSlots, 0, 0, itemStorage)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="Storage" /> class.
    /// </summary>
    /// <param name="numberOfSlots">The number of slots.</param>
    /// <param name="boxOffset">The box offset, which is the first index where the 2-dimensional box starts.</param>
    /// <param name="slotOffset">The slot offset, which means at which <see cref="Item.ItemSlot" /> this instance starts.</param>
    /// <param name="itemStorage">The item storage.</param>
    public Storage(int numberOfSlots, int boxOffset, int slotOffset, ItemStorage itemStorage)
    {
        this.ItemArray = new Item?[numberOfSlots];
        this._rows = (numberOfSlots - boxOffset) / InventoryConstants.RowSize;
        this._usedSlots = new bool[this._rows, InventoryConstants.RowSize];
        this.ItemStorage = itemStorage;
        this._slotOffset = slotOffset;
        this._boxOffset = boxOffset;

        var lastSlot = numberOfSlots + slotOffset - 1;
        List<Item>? unfittingItems = null;
        this.ItemStorage.Items
            .Where(item => item.ItemSlot <= lastSlot && item.ItemSlot >= slotOffset)
            .Where(item => item.Definition is not null)
            .ForEach(item =>
            {
                if (!this.AddItemInternal((byte)(item.ItemSlot - slotOffset), item))
                {
                    (unfittingItems ??= new()).Add(item);
                }
            });

        if (unfittingItems is null)
        {
            return;
        }

        // we first try to add them.
        for (var index = unfittingItems.Count - 1; index >= 0; index--)
        {
            var item = unfittingItems[index];
            var freeSlot = this.CheckInvSpace(item);

            if (freeSlot is not null && this.ContainsSlot(freeSlot.Value) && this.AddItem(freeSlot.Value, item))
            {
                unfittingItems.RemoveAt(index);
                if (this.ItemStorage.Items.Count(i => item == i) > 1)
                {
                    this.ItemStorage.Items.Remove(item);
                }
            }
        }

        if (unfittingItems.Count > 0)
        {
            throw new ArgumentException($"Some items do not fit into the storage: {string.Join(';', unfittingItems)}");
        }
    }

    /// <inheritdoc/>
    public ItemStorage ItemStorage { get; }

    /// <summary>
    /// Gets or sets the optional maximum amount of money this storage may hold. When set,
    /// <see cref="TryAddMoney"/> enforces the cap at the storage layer so every call path
    /// (not just the transfer wrappers) respects it. <c>null</c> means only int.MaxValue applies.
    /// </summary>
    internal int? MaximumMoney { get; init; }
    /// <inheritdoc/>
    public IEnumerable<Item> Items
    {
        get { return this.ItemArray.Where(i => i is not null).Select(item => item!).Concat(this.Extensions.SelectMany(ext => ext.Items)); }
    }

    /// <inheritdoc/>
    public IEnumerable<byte> FreeSlots
    {
        get
        {
            for (int row = 0; row < this._rows; row++)
            {
                for (int column = 0; column < InventoryConstants.RowSize; column++)
                {
                    if (!this._usedSlots[row, column])
                    {
                        yield return this.GetSlot(column, row);
                    }
                }
            }

            foreach (var extensionSlot in this.Extensions.SelectMany(e => e.FreeSlots))
            {
                yield return extensionSlot;
            }
        }
    }

    /// <inheritdoc/>
    public IEnumerable<IStorage> Extensions { get; protected set; } = [];

    /// <summary>
    /// Gets the item array with the <see cref="Item.ItemSlot"/> minus <see cref="_slotOffset"/> as index.
    /// </summary>
    protected Item?[] ItemArray { get; }

    /// <inheritdoc/>
    public virtual async ValueTask<bool> AddItemAsync(byte slot, Item item)
    {
        if (this.ContainsSlot(slot))
        {
            return this.AddItem(slot, item);
        }

        if (this.Extensions.FirstOrDefault(ext => ext.ContainsSlot(slot)) is { } extension)
        {
            return await extension.AddItemAsync(slot, item).ConfigureAwait(false);
        }

        return false;
    }

    /// <inheritdoc/>
    public async ValueTask<bool> AddItemAsync(Item item)
    {
        var freeSlot = this.CheckInvSpace(item);
        if (freeSlot is null)
        {
            return false;
        }

        if (this.ContainsSlot((byte)freeSlot))
        {
            return this.AddItem((byte)freeSlot, item);
        }

        foreach (var extension in this.Extensions)
        {
            if (await extension.AddItemAsync(item).ConfigureAwait(false))
            {
                return true;
            }
        }

        return false;
    }

    /// <inheritdoc/>
    public bool TryAddMoney(int value)
    {
        if (value < 0)
        {
            return false;
        }

        lock (this._moneyLock)
        {
            // Negative amounts would silently reverse the operation (uint -> int cast at call sites);
            // do the arithmetic in long to avoid integer overflow as well.
            var newTotal = (long)this.ItemStorage.Money + value;
            if (newTotal < 0 || newTotal > int.MaxValue)
            {
                return false;
            }

            // Enforce the configured storage cap here (not only in the transfer wrappers) so money can't
            // exceed MaximumInventoryMoney / MaximumVaultMoney through any other call path.
            if (this.MaximumMoney is { } maxMoney && newTotal > maxMoney)
            {
                return false;
            }

            this.ItemStorage.Money = (int)newTotal;
            return true;
        }
    }

    /// <inheritdoc/>
    public bool TryRemoveMoney(int value)
    {
        if (value < 0)
        {
            return false;
        }

        lock (this._moneyLock)
        {
            var newTotal = (long)this.ItemStorage.Money - value;
            if (newTotal < 0)
            {
                return false;
            }

            this.ItemStorage.Money = (int)newTotal;
            return true;
        }
    }

    internal static (byte Width, byte Height) GetFootprint(Item item)
    {
        if (item.Definition is not { } definition)
        {
            return (0, 0);
        }

        // Unpersisted legacy objects can omit both dimensions. Reserve a real cell, never a zero-area box.
        return definition.Width == 0 && definition.Height == 0 && item.GetId() == Guid.Empty
            ? ((byte)1, (byte)1)
            : (definition.Width, definition.Height);
    }

    /// <inheritdoc/>
    public byte? CheckInvSpace(Item item)
    {
        item.ThrowNotInitializedProperty(item.Definition is null, nameof(item.Definition));

        var (width, height) = GetFootprint(item);
        if (width == 0 || height == 0)
        {
            return null;
        }

        // Find free Space in the Inventory and return the slot where the Item can be placed
        // Check every slot if it fits
        for (byte row = 0; row < this._rows; row++)
        {
            for (byte column = 0; column < InventoryConstants.RowSize; column++)
            {
                if (this.FitsInside(row, column, width, height))
                {
                    return (byte)((row * InventoryConstants.RowSize) + column + this._boxOffset + this._slotOffset);
                }
            }
        }

        foreach (var extension in this.Extensions)
        {
            if (extension.CheckInvSpace(item) is { } slot)
            {
                return slot;
            }
        }

        return null;
    }

    /// <inheritdoc/>
    public async ValueTask<bool> TryTakeAllAsync(IStorage anotherStorage)
    {
        if (ReferenceEquals(this, anotherStorage))
        {
            return true;
        }

        var completed = false;
        var plan = anotherStorage.Items.Select(item => (item.ItemSlot, Item: item)).ToArray();
        var attempted = new List<(byte Slot, Item Item)>();
        try
        {
            foreach (var entry in plan)
            {
                attempted.Add(entry);
                await anotherStorage.RemoveItemAsync(entry.Item).ConfigureAwait(false);
                if (!await this.AddItemAsync(entry.Item).ConfigureAwait(false))
                {
                    return false;
                }
            }

            completed = true;
            return true;
        }
        finally
        {
            if (!completed)
            {
                await this.RollBackBulkMoveAsync(anotherStorage, attempted).ConfigureAwait(false);
            }
        }
    }

    private async ValueTask RollBackBulkMoveAsync(IStorage source, List<(byte Slot, Item Item)> attempted)
    {
        for (var i = attempted.Count - 1; i >= 0; i--)
        {
            var (slot, item) = attempted[i];
            if (this.Items.Contains(item))
            {
                await this.RemoveItemAsync(item).ConfigureAwait(false);
            }

            if (!ReferenceEquals(source.GetItem(slot), item)
                && !await source.AddItemAsync(slot, item).ConfigureAwait(false))
            {
                throw new InvalidOperationException("Bulk move could not restore an original slot.");
            }
        }
    }

    /// <inheritdoc/>
    public Item? GetItem(byte inventorySlot)
    {
        if (this.ContainsSlot(inventorySlot))
        {
            var index = inventorySlot - this._slotOffset;
            if (index < this.ItemArray.Length)
            {
                return this.ItemArray[index];
            }
        }

        var extension = this.Extensions.FirstOrDefault(ext => ext.ContainsSlot(inventorySlot));
        return extension?.GetItem(inventorySlot);
    }

    /// <inheritdoc />
    public IEnumerable<Item> FindItemsByDefinition(ItemDefinition definition)
    {
        var primaryMatches = this.ItemArray
            .Where(i => i != null && i.Definition == definition)
            .Select(i => i!);

        var extensionMatches = this.Extensions?
            .SelectMany(extension => extension.FindItemsByDefinition(definition))
            ?? Enumerable.Empty<Item>();

        return primaryMatches.Concat(extensionMatches);
    }

    /// <inheritdoc/>
    public virtual async ValueTask RemoveItemAsync(Item item)
    {
        if (this.ContainsSlot(item.ItemSlot))
        {
            var slot = item.ItemSlot - this._slotOffset;

            // Verify slot identity before clearing it: otherwise an item whose ItemSlot points at a
            // different object's slot would clear the wrong slot (only the slot number was checked).
            if (!ReferenceEquals(this.ItemArray[slot], item))
            {
                return;
            }

            this.ItemArray[slot] = null;
            if (slot >= this._boxOffset)
            {
                var columnIndex = this.GetColumnIndex(slot);
                var rowIndex = this.GetRowIndex(slot);
                this.SetItemUsedSlots(item, columnIndex, rowIndex, false);
            }

            this.ItemStorage.Items.Remove(item);
        }
        else if (this.Extensions.FirstOrDefault(ext => ext.ContainsSlot(item.ItemSlot)) is { } extension)
        {
            await extension.RemoveItemAsync(item).ConfigureAwait(false);
        }
        else
        {
            // ignore it.
        }
    }

    /// <inheritdoc/>
    public virtual void Clear()
    {
        this.ItemStorage.Items.Clear();
        this.ItemArray.ClearToDefaults();
        this._usedSlots.ClearToDefaults();

        foreach (var extension in this.Extensions)
        {
            extension.Clear();
        }
    }

    /// <summary>
    /// Determines whether the slot belongs to this storage, or not.
    /// Extensions are not considered here.
    /// </summary>
    /// <param name="slot">The slot.</param>
    /// <returns>
    ///   <c>true</c> if the slot belongs to this storage; otherwise, <c>false</c>.
    /// </returns>
    public bool ContainsSlot(byte slot)
    {
        if (slot < this._slotOffset)
        {
            return false;
        }

        if (slot >= this._slotOffset + this.ItemArray.Length)
        {
            return false;
        }

        return true;
    }

    /// <summary>
    /// Adds the item to the internal data structures.
    /// </summary>
    /// <param name="slot">The slot.</param>
    /// <param name="item">The item.</param>
    /// <returns><c>True</c>, if successful; Otherwise, <c>false</c>.</returns>
    protected bool AddItemInternal(byte slot, Item item)
    {
        item.ThrowNotInitializedProperty(item.Definition is null, nameof(item.Definition));

        var (width, height) = GetFootprint(item);
        // slot is a storage-relative index (caller subtracted _slotOffset); a
        // derived storage could pass an out-of-range value, so bound it before
        // indexing the fixed-size array.
        if (slot >= this.ItemArray.Length
            || (slot >= this._boxOffset && (width == 0 || height == 0)))
        {
            return false;
        }

        if (this.ItemArray[slot] != null)
        {
            return false;
        }

        if (slot < this._boxOffset)
        {
            if (this.ItemArray[slot] is null)
            {
                this.ItemArray[slot] = item;
                return true;
            }

            return false;
        }

        var columnIndex = this.GetColumnIndex(slot);
        var rowIndex = this.GetRowIndex(slot);
        if (!this.FitsInside((byte)rowIndex, (byte)columnIndex, width, height))
        {
            return false;
        }

        this.ItemArray[slot] = item;
        this.SetItemUsedSlots(item, columnIndex, rowIndex);
        return true;
    }

    private bool AddItem(byte slot, Item item)
    {
        var result = this.AddItemInternal((byte)(slot - this._slotOffset), item);
        if (result)
        {
            this.ItemStorage.Items.Add(item);
            item.ItemSlot = slot;
        }

        return result;
    }

    private byte GetSlot(int column, int row)
    {
        byte result = (byte)(this._slotOffset + this._boxOffset + column + (row * InventoryConstants.RowSize));
        return result;
    }

    private void SetItemUsedSlots(Item item, int columnIndex, int rowIndex, bool used = true)
    {
        var (width, height) = GetFootprint(item);
        for (int r = rowIndex; r < rowIndex + height; r++)
        {
            for (int c = columnIndex; c < columnIndex + width; c++)
            {
                if (r < this._rows && c < InventoryConstants.RowSize)
                {
                    this._usedSlots[r, c] = used;
                }
            }
        }
    }

    private int GetColumnIndex(int slot)
    {
        return (slot - this._boxOffset) % InventoryConstants.RowSize;
    }

    private int GetRowIndex(int slot)
    {
        return (slot - this._boxOffset) / InventoryConstants.RowSize;
    }

    private bool FitsInside(byte row, byte column, byte x, byte y)
    {
        int rowCount = this._usedSlots.GetLength(0);
        int columnCount = this._usedSlots.GetLength(1);
        if ((rowCount >= row + y) && (columnCount >= column + x))
        {
            for (byte currentRow = row; currentRow < row + y; currentRow++)
            {
                for (byte currentColumn = column; currentColumn < column + x; currentColumn++)
                {
                    if (this._usedSlots[currentRow, currentColumn])
                    {
                        return false;
                    }
                }
            }
        }
        else
        {
            return false;
        }

        return true;
    }
}
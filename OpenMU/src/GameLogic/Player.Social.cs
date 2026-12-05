// <copyright file="Player.Social.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 组队和公会邀请、公会状态及战争上下文。
// 入口：Party、PendingAllianceRequest、GuildStatus。
// 协作：共享 Player.cs 持有的状态和依赖。
// 属性类型保留与组队、公会实例调用者的兼容性。

namespace MUnique.OpenMU.GameLogic;

using System;
using System.Globalization;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

public partial class Player
{
    /// <inheritdoc/>
    public IPartyMember? LastPartyRequester { get; set; }

    /// <summary>
    /// Gets or sets the last guild requester.
    /// </summary>
    public Player? LastGuildRequester { get; set; }

    /// <summary>
    /// Gets or sets the player who sent a pending alliance request to this player.
    /// </summary>
    public (Player? Player, GuildRelationshipType RelationshipType,
        GuildRelationshipRequestType RequestType) PendingAllianceRequest { get; set; }

    /// <summary>
    /// Gets or sets the guild war context.
    /// </summary>
    public GuildWarContext? GuildWarContext { get; set; }

    /// <inheritdoc/>
    public GuildMemberStatus? GuildStatus { get; set; }

    /// <inheritdoc/>
    public Party? Party { get; set; }
}

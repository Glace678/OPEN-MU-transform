// <copyright file="Player.Progression.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 击杀经验和持久化协调入口。
// 入口：AddExpAfterKillAsync、SaveProgressAsync。
// 协作：共享 Player.cs 持有的状态和依赖。
// 保存串行化仍由 PlayerPersistence 实现。
namespace MUnique.OpenMU.GameLogic;

using System;
using System.Threading;

/// <content>
/// Experience progression and persistence coordination members of <see cref="Player"/>.
/// </content>
public partial class Player
{
    /// <summary>
    /// Adds experience points after killing the target object.
    /// </summary>
    /// <param name="killedObject">The killed object.</param>
    /// <returns>The gained experience.</returns>
    public ValueTask<int> AddExpAfterKillAsync(IAttackable killedObject) => this._experience.AddAfterKillAsync(
        killedObject);

    /// <summary>
    /// Calculates the amount of experience gained after a kill, without applying it to the character.
    /// </summary>
    /// <param name="killedObject">The killed monster.</param>
    /// <returns>The calculated experience amount.</returns>
    public ValueTask<int> CalculateExpAfterKillAsync(IAttackable killedObject)
        => this._experience.CalculateAfterKillAsync(killedObject);

    /// <summary>
    /// Adds the master experience to the current character.
    /// </summary>
    /// <param name="experience">The experience that should be added.</param>
    /// <param name="killedObject">The killed object that caused the experience gain.</param>
    public ValueTask AddMasterExperienceAsync(int experience, IAttackable? killedObject)
        => this._experience.AddMasterExperienceAsync(experience, killedObject);

    /// <summary>
    /// Adds the experience to the current character.
    /// </summary>
    /// <param name="experience">The experience that should be added.</param>
    /// <param name="killedObject">The killed object that caused the experience gain.</param>
    public ValueTask AddExperienceAsync(int experience, IAttackable? killedObject)
        => this._experience.AddExperienceAsync(experience, killedObject);

    /// <summary>
    /// Saves the progress of the player.
    /// </summary>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>Success of the save operation.</returns>
    public ValueTask<bool> SaveProgressAsync(CancellationToken cancellationToken = default)
        => this._persistence.SaveProgressAsync(cancellationToken);

    /// <summary>
    /// Runs the given operation while holding this player's persistence lock, so that context
    /// mutations and progress saves for the player never run concurrently.
    /// See <see cref="PlayerPersistence"/> for the rationale and the lock ordering invariant.
    /// </summary>
    /// <typeparam name="T">The result type of the operation.</typeparam>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The result of the operation.</returns>
    public ValueTask<T> RunPersistenceExclusiveAsync<T>(
        Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
        => this._persistence.RunExclusiveAsync(operation, cancellationToken);

    /// <summary>
    /// Runs the given operation while holding this player's persistence lock.
    /// See <see cref="PlayerPersistence"/> for the rationale.
    /// </summary>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>A value task which completes when the operation completed.</returns>
    public ValueTask RunPersistenceExclusiveAsync(
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
        => this._persistence.RunExclusiveAsync(operation, cancellationToken);

    /// <summary>
    /// Tries to run an exclusive operation for this player without violating the persistence lock order.
    /// </summary>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns><see langword="true"/> if executed; <see langword="false"/> if rejected by lock order.</returns>
    public ValueTask<bool> TryRunPersistenceExclusiveAsync(
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
        => this._persistence.TryRunExclusiveAsync(operation, cancellationToken);

    /// <summary>Runs a two-player domain operation without reversing the persistence lock order.</summary>
    /// <param name="other">The second participant.</param>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>A value task which completes when the operation completed.</returns>
    public ValueTask RunWithParticipantAsync(
        Player other,
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
        => PlayerPersistence.RunOrderedExclusiveAsync(this, other, operation, cancellationToken);

    /// <summary>Runs a two-player domain operation returning its result.</summary>
    /// <typeparam name="T">The result type.</typeparam>
    /// <param name="other">The second participant.</param>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The result of the operation.</returns>
    public ValueTask<T> RunWithParticipantAsync<T>(
        Player other,
        Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
        => PlayerPersistence.RunOrderedExclusiveAsync(this, other, operation, cancellationToken);

    /// <summary>
    /// Tries to run a two-player domain operation without reversing an already-held persistence lock order.
    /// </summary>
    /// <param name="other">The second participant.</param>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns><see langword="true"/> if executed; <see langword="false"/> if rejected by lock order.</returns>
    public ValueTask<bool> TryRunWithParticipantAsync(
        Player other,
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
        => PlayerPersistence.TryRunOrderedExclusiveAsync(this, other, operation, cancellationToken);

    /// <summary>
    /// Tries to run a two-player domain operation returning its result without reversing an already-held lock order.
    /// </summary>
    /// <typeparam name="T">The result type.</typeparam>
    /// <param name="other">The second participant.</param>
    /// <param name="operation">The operation to run exclusively.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>A tuple indicating whether execution succeeded and the operation result.</returns>
    public ValueTask<(bool Executed, T? Result)> TryRunWithParticipantAsync<T>(
        Player other,
        Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
        => PlayerPersistence.TryRunOrderedExclusiveAsync(this, other, operation, cancellationToken);
}

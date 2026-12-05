// <copyright file="DeferredAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.GameLogic.PlayerActions;

using System.Threading;

/// <summary>Launches a detached timeline without inheriting a packet's AsyncLocal persistence lock ownership.</summary>
internal static class DeferredAction
{
    public static void Start(Func<Task> action)
    {
        if (ExecutionContext.IsFlowSuppressed())
        {
            _ = Task.Run(action);
            return;
        }

        using (ExecutionContext.SuppressFlow())
        {
            _ = Task.Run(action);
        }
    }
}

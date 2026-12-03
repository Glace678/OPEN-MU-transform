// <copyright file="SoloTidesRecordProviderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.Persistence;
using NUnit.Framework;

/// <summary>Demo and database persistence must resolve the same logical character to their own type.</summary>
[TestFixture]
public class SoloTidesRecordProviderTests
{
    /// <summary>Only reads type metadata; no database connection, table, migration or save file is needed.</summary>
    [Test]
    public async Task ConcurrentCharacterResolutionHonorsEachProviderAsync()
    {
        var demo = typeof(BasicModel.Account).Assembly;
        var database = typeof(EntityFramework.PersistenceContextProvider).Assembly;
        var work = Enumerable.Range(0, 16).Select(i => Task.Run(() =>
        {
            var assembly = i % 2 == 0 ? demo : database;
            var actual = assembly.GetPersistentTypeOf<Character>();
            return actual.Assembly == assembly && actual.BaseType == typeof(Character);
        }));
        Assert.That(await Task.WhenAll(work), Is.All.True);
    }
}

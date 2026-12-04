// <copyright file="20261204000100_AddSoloTidesCharacterCompletion.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework.Migrations;

using Microsoft.EntityFrameworkCore.Infrastructure;
using Microsoft.EntityFrameworkCore.Migrations;

/// <summary>Optional first-clear metadata on the save, not a foreign key to a temporary profile attribute.</summary>
[DbContext(typeof(EntityDataContext))]
[Migration("20261204000100_AddSoloTidesCharacterCompletion")]
public class AddSoloTidesCharacterCompletion : Migration
{
    protected override void Up(MigrationBuilder migrationBuilder) =>
        migrationBuilder.AddColumn<bool>(name: "SoloTidesCleared", schema: "data", table: "Character", type: "boolean", nullable: false, defaultValue: false);

    protected override void Down(MigrationBuilder migrationBuilder) =>
        migrationBuilder.DropColumn(name: "SoloTidesCleared", schema: "data", table: "Character");
}

// <copyright file="SharedWritingReference.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text;

/// <summary>A provider-independent reference containing authored world material, never a player's turn data.</summary>
internal sealed record SharedWritingReference(string Text, int Cl100kTokens, int O200kTokens)
{
    /// <summary>The largest token floor verified by both offline tokenizers.</summary>
    internal const int MaxVerifiedMinimum = 13028;

    private static readonly Lazy<SharedWritingReference[]> Profiles = new(Create);

    /// <summary>Finds the smallest authored reference satisfying the requested token floor.</summary>
    /// <param name="minimum">The requested number of tokens.</param>
    /// <returns>A verified reference, or null if the threshold is out of range.</returns>
    internal static SharedWritingReference? For(int minimum) => Profiles.Value.FirstOrDefault(
        p => minimum > 0 && Math.Min(p.Cl100kTokens, p.O200kTokens) >= minimum);

    private static SharedWritingReference[] Create()
    {
        var rules = "OpenMU immutable writing rules:\n" + Resource("OpenMU.Narrative.v2");
        var atlas = rules + "\nFounding atlas and cast:\n" + Resource("OpenMU.Narrative.Continent.v2");
        var full = atlas + "\nMultilingual house glossary:\n" + Resource("OpenMU.Narrative.Locale.v2");
        return [new(rules, 1886, 1877), new(atlas, 7993, 6708), new(full, 15691, MaxVerifiedMinimum)];
    }

    private static string Resource(string name)
    {
        using var stream = typeof(SharedWritingReference).Assembly.GetManifestResourceStream(name)
            ?? throw new InvalidDataException("Missing authored reference " + name);
        using var reader = new StreamReader(stream, Encoding.UTF8);
        var text = new StringBuilder();
        while (reader.ReadLine() is { } line)
        {
            text.Append(line.Trim());
        }

        return text.ToString();
    }
}

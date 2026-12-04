// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Globalization;

/// <summary>Four independent director controls. None changes combat attributes or the economy.</summary>
public sealed record GenreProfile(int Action, int Discovery, int Mystery, int Survival)
{
    public static GenreProfile Adventure { get; } = new(35, 85, 45, 20);

    public int EncounterThreshold => 2 + ((100 - this.Action) / 20);

    public int PressureStep => 1 + (this.Action / 25) + (this.Survival / 40);

    public int CourierMinutes => 1 + ((100 - this.Mystery) / 25);

    public string Route => new[] { (this.Action, "action"), (this.Discovery, "discovery"), (this.Mystery, "mystery"), (this.Survival, "survival") }
        .OrderByDescending(x => x.Item1).First().Item2;

    public static bool TryParse(string value, out GenreProfile genre)
    {
        genre = value.Trim().ToLowerInvariant() switch
        {
            "action" => new(90, 35, 20, 40),
            "discovery" => Adventure,
            "mystery" => new(20, 55, 95, 30),
            "survival" => new(55, 40, 30, 95),
            _ => null!,
        };
        if (genre is not null) return true;
        var fields = value.Split(',');
        var numbers = new int[4];
        if (fields.Length != numbers.Length)
        {
            var words = value.ToLowerInvariant();
            string[][] signals = [["combat", "duel", "battle", "action", "战斗", "动作", "宿敌"], ["explor", "discover", "adventure", "探索", "遗迹", "冒险"],
                ["myster", "detect", "intrigue", "social", "悬疑", "推理", "社交"], ["surviv", "scarcity", "chronicle", "生存", "世代", "求生"]];
            for (var i = 0; i < numbers.Length; i++) numbers[i] = Math.Min(100, 20 + (45 * signals[i].Count(words.Contains)));
            if (numbers.All(n => n == 20)) return false;
            genre = new(numbers[0], numbers[1], numbers[2], numbers[3]); return true;
        }
        for (int i = 0; i < numbers.Length; i++)
        {
            if (!int.TryParse(fields[i].Trim(), NumberStyles.None, CultureInfo.InvariantCulture, out numbers[i]) || numbers[i] > 100) return false;
        }

        genre = new(numbers[0], numbers[1], numbers[2], numbers[3]);
        return true;
    }
}

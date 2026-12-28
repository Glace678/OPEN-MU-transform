// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 描述题材偏好并解析导演选择。
// TrySelect
// StoryDirector 写入并供 PromptBook 和蓝图消费。
// 保留已持久化的题材键与维度边界。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Globalization;

/// <summary>Four independent director controls. None changes combat attributes or the economy.</summary>
public sealed record GenreProfile(int Action, int Discovery, int Mystery, int Survival)
{
    private static readonly string[][] Signals =
    [
        ["combat", "duel", "battle", "action", "战斗", "动作", "宿敌"],
        ["explor", "discover", "adventure", "探索", "遗迹", "冒险"],
        ["myster", "detect", "intrigue", "social", "悬疑", "推理", "社交"],
        ["surviv", "scarcity", "chronicle", "生存", "世代", "求生"],
    ];

    public static GenreProfile Adventure { get; } = new(35, 85, 45, 20);

    public int EncounterThreshold => 2 + ((100 - this.Action) / 20);

    public int PressureStep => 1 + (this.Action / 25) + (this.Survival / 40);

    public int CourierMinutes => 1 + ((100 - this.Mystery) / 25);

    public string Route
    {
        get
        {
            var best = this.Action;
            var route = "action";
            if (this.Discovery > best)
            {
                best = this.Discovery;
                route = "discovery";
            }

            if (this.Mystery > best)
            {
                best = this.Mystery;
                route = "mystery";
            }

            if (this.Survival > best)
            {
                route = "survival";
            }

            return route;
        }
    }

    /// <summary>Open vocabulary for world style, plus explicit mechanical weights when the name has no known genre signals.</summary>
    public static bool TrySelect(string input, GenreProfile previous, out GenreProfile genre, out string label)
    {
        var name = input.Trim();
        label = string.Empty;
        genre = previous;
        if (name.Length == 0 || Encoding.UTF8.GetByteCount(name) > 220 || name.Any(char.IsControl))
        {
            return false;
        }

        var parts = name.Split('|');
        if (parts.Length > 2)
        {
            return false;
        }

        if (parts.Length == 2)
        {
            label = parts[0].Trim();
            return label.Length > 0 && TryParseWeights(parts[1].Trim(), out genre);
        }

        if (TryParse(name, out var known))
        {
            genre = known;
            label = name;
            return true;
        }

        // A malformed numeric vector must not silently turn into a title. For unfamiliar poetry keep
        // the last rules rather than inventing a relationship between a made-up genre and game balance.
        if (!name.Any(char.IsLetter) || (name.Count(c => c == ',') == 3 && char.IsDigit(name[0])))
        {
            return false;
        }

        label = name;
        return true;
    }

    public static bool TryParse(string value, out GenreProfile genre)
    {
        var normalized = value.Trim().ToLowerInvariant();
        genre = normalized switch
        {
            "action" => new(90, 35, 20, 40),
            "discovery" => Adventure,
            "mystery" => new(20, 55, 95, 30),
            "survival" => new(55, 40, 30, 95),
            _ => null!,
        };
        if (genre is not null)
        {
            return true;
        }

        var fields = normalized.Split(',');
        if (fields.Length == 4)
        {
            return TryParseWeights(fields, out genre);
        }

        var numbers = new int[4];
        for (var i = 0; i < numbers.Length; i++)
        {
            numbers[i] = Math.Min(100, 20 + (45 * Signals[i].Count(normalized.Contains)));
        }

        if (numbers.All(n => n == 20))
        {
            return false;
        }

        genre = new(numbers[0], numbers[1], numbers[2], numbers[3]);
        return true;
    }

    private static bool TryParseWeights(string value, out GenreProfile genre)
    {
        return TryParseWeights(value.Split(','), out genre);
    }

    private static bool TryParseWeights(string[] fields, out GenreProfile genre)
    {
        genre = null!;
        if (fields.Length != 4)
        {
            return false;
        }

        var numbers = new int[4];
        for (var i = 0; i < numbers.Length; i++)
        {
            if (!int.TryParse(fields[i].Trim(), NumberStyles.None, CultureInfo.InvariantCulture, out numbers[i])
                || numbers[i] > 100)
            {
                return false;
            }
        }

        genre = new(numbers[0], numbers[1], numbers[2], numbers[3]);
        return true;
    }
}

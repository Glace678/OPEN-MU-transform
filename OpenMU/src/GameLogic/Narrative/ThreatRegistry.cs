// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 将战斗记录映射为叙事威胁称呼。
// Epithet
// 见证报告与主线面板引用对应地区的威胁。
// 输入使用真实事件的怪物及地区标识。

namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Stock boss catalog plus a deterministic, data-based fallback for configured elites.</summary>
public static class ThreatRegistry
{
    private static readonly Dictionary<int, WorldBlueprint.Pair> Bosses = new()
    {
        [42] = new("Red Dragon","红龙王","紅龍王"), [44] = new("Golden Dragon","黄金巨龙","黃金巨龍"), [18] = new("Gorgon","戈登","戈登"),
            [25] = new("Ice Queen","冰后","冰后"),
        [38] = new("Balrog","巴洛克","巴洛克"), [49] = new("Hydra","海魔希特拉","海魔希特拉"), [59] = new("Zaikan","炽炎魔扎伊坎","熾炎魔扎伊坎"),
        [63] = new("Death Beam Knight","死光骑士","死光騎士"), [77] = new("Dark Phoenix","天魔菲尼斯","天魔菲尼斯"),
        [135] = new("White Wizard","白巫师","白巫師"), [275] = new("Illusion of Kundun","昆顿幻影","昆頓幻影"),
        [295] = new("Erohim","厄罗希姆","厄羅希姆"), [309] = new("Hell Maine","地狱迈恩","地獄邁恩"),
        // Stock client Monster IDs, not model indexes; see GlobalEnums_Late2.h.
        [349]=new("Balgass","巴尔加斯","巴爾加斯"), [361]=new("Nightmare","梦魇","夢魘"),
        [362]=new("Maya’s left hand","玛雅左手","瑪雅左手"), [363]=new("Maya’s right hand","玛雅右手","瑪雅右手"),
        [364]=new("Maya","玛雅","瑪雅"), [459] = new("Selupan","蜘蛛领主塞鲁潘","蜘蛛領主塞魯潘"),
    };

    public static bool IsStrong(int number, int level, float health, TimeSpan respawn, string? designation = null) =>
        Bosses.ContainsKey(number) || string.Equals(designation,"Skeleton King",StringComparison.OrdinalIgnoreCase) ||
        string.Equals(designation,"Skull King",StringComparison.OrdinalIgnoreCase) || (level >= 45
            && respawn >= TimeSpan.FromMinutes(12) && health >= level * 24f) ||
        (level >= 95 && respawn >= TimeSpan.FromMinutes(4) && health >= level * 50f);

    public static string Name(int id, NarrativeLocale l) => Bosses.TryGetValue(id, out var name) ? name.In(l) :
        l.Choose("Marked adversary #" + id, "刻印强敌 " + id, "刻印強敵 " + id);

    public static string Epithet(int id, string region, NarrativeLocale l) => Name(id, l) + " · " +
        ((Math.Abs(WorldBlueprint.MapId(region)) % 3) switch
        {
            0 => l.Choose("the Oathscarred","裂誓者"), 1 => l.Choose("the Unforgotten","未忘者"), _ => l.Choose(
                "the Last Hunter","末猎者","末獵者"),
        });
}

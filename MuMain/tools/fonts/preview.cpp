// Headless preview of the actual game painter (not a screenshot of a running client).
#include "Core/Text/GamePixelFont.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
using namespace mu::pixel;
int main(int argc, char** argv)
{
    if (argc != 3)
        return 2;
    std::vector<unsigned char> pack;
    for (int i = 0;; ++i)
    {
        char n[48];
        std::snprintf(n, sizeof(n), "mu-grid-%02d.muf", i);
        std::ifstream f(std::filesystem::path(argv[1]) / n, std::ios::binary);
        if (!f)
            break;
        pack.insert(pack.end(), std::istreambuf_iterator<char>(f), {});
    }
    Atlas a;
    if (!a.open(pack))
        return 3;
    constexpr int              w = 800, h = 438;
    std::vector<unsigned char> buf(w * h * 3);
    Surface                    surf{buf.data(), w, h, w * 3};
    auto                       rect = [&](int x, int y, int width, int height, Color c) {
        for (int i = y; i < y + height; ++i)
            for (int j = x; j < x + width; ++j)
                std::copy(c.begin(), c.end(), buf.begin() + (i * w + j) * 3);
    };
    Color night{25, 20, 17}, panel{38, 33, 27}, gold{109, 193, 245}, white{217, 229, 235}, muted{163, 168, 163},
        green{147, 207, 137};
    rect(0, 0, w, h, night);
    auto draw = [&](int x, int y, int size, const wchar_t* text, Color ink, bool b = false, Region r = Region::Common,
                    bool onPanel = true) { Paint(a, r, text, size, b, surf, x, y, ink, onPanel ? panel : night); };
    draw(24, 15, 32, L"MU GRID 16    /    洛兰 · LORENCIA", gold, true, Region::Common, false);
    draw(24, 55, 16, L"Shared game renderer  |  original resolution: 800 x 438", muted, false, Region::Common, false);
    rect(20, 89, 360, 163, panel);
    rect(394, 89, 386, 163, panel);
    rect(20, 265, 760, 152, panel);
    draw(34, 102, 20, L"角色  /  CHARACTER", gold, true);
    draw(34, 141, 16, L"剑士 · 等级 24    HP 135 / 160", white);
    draw(34, 169, 16, L"武器商人    回城卷轴  14 Zen", white);
    draw(34, 202, 12, L"交易完成：药水 ×3    [Enter] 聊天", green);
    draw(34, 224, 11, L"小字号：库存 18 / 40   设置 · 画面", muted);
    draw(408, 102, 20, L"语言  /  LANGUAGES", gold, true);
    draw(408, 143, 16, L"返還 · 臺灣   骨 · 直 · 道", white, false, Region::Traditional);
    draw(408, 168, 16, L"日本語  巻物  骨 · 直 · 道", white, false, Region::Japanese);
    draw(408, 193, 16, L"한국어     Tiếng Việt", white);
    draw(408, 218, 16, L"Українська  /  Русский", white);
    draw(34, 277, 20, L"聊天  /  PARTY", gold, true);
    draw(34, 316, 16, L"[队伍] Aria: 出发吗？  现在就去冰风谷。", white);
    draw(34, 342, 16, L"[Gildia] Łukasz: Déjà prêt.   /   Já estou pronto.", white);
    draw(34, 368, 16, L"[隊伍] 龍: 入口見！   /   힐러 준비됐어요.", green, false, Region::Traditional);
    draw(34, 395, 12, L"11/12/16/20/32 px   |   Source: GNU Unifont   |   No operating-system fallback", muted);
    std::ofstream f(argv[2], std::ios::binary);
    f << "P6\n" << w << ' ' << h << "\n255\n";
    for (std::size_t i = 0; i < buf.size(); i += 3)
    {
        f.put(buf[i + 2]);
        f.put(buf[i + 1]);
        f.put(buf[i]);
    }
    return f ? 0 : 4;
}

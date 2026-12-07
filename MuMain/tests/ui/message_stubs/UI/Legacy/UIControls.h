#pragma once
namespace SEASON3B
{
inline bool CheckMouseIn(int x, int y, int width, int height)
{
    return MouseX >= x && MouseX < x + width && MouseY >= y && MouseY < y + height;
}
inline int pressedKey{};
inline bool IsPress(int key)
{
    return key != 0 && key == pressedKey;
}
}

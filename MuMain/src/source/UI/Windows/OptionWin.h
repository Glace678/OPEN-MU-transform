#pragma once
#include "UI/Widgets/Win.h"

class COptionWin : public CWin
{
public:
    void Create();
    void Show(bool visible) override;
};

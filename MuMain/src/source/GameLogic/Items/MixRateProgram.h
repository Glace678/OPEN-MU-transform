// Purpose: Evaluate authored mix-recipe formulas independently of the UI and inventory.
// Entry points: EvaluateMixRate and TruncateRate.
// Collaborators: Decoded MIXRATE_TOKEN spans and per-mix numeric inputs.
// Invariant: Preserve authored operator order, float arithmetic, and explicit integer truncation.
#pragma once

#include <cmath>
#include <limits>
#include <span>

#include "MixRateTokens.h"

namespace GameLogic::Items
{
struct MixRateInputs
{
    float maxRate{};
    float itemTotal{};
    float wingTotal{};
    float excellentTotal{};
    float equipmentTotal{};
    float setTotal{};
    float firstLevel{};
    float nonJewelTotal{};
    bool lucky{};
};

inline int TruncateRate(float value)
{
    if (!std::isfinite(value))
        return 0;
    if (static_cast<double>(value) >= std::numeric_limits<int>::max())
        return std::numeric_limits<int>::max();
    if (static_cast<double>(value) <= std::numeric_limits<int>::min())
        return std::numeric_limits<int>::min();
    return static_cast<int>(value);
}

namespace Detail
{
using namespace SEASON3A;

class RateReader
{
public:
    RateReader(std::span<const MIXRATE_TOKEN> tokens, const MixRateInputs& values)
        : m_tokens(tokens), m_values(values)
    {}

    float Sum()
    {
        float value = 0.0f;
        while (!AtEnd() && Op() != MRCP_RP)
        {
            switch (Op())
            {
                case MRCP_ADD:
                    ++m_cursor;
                    value += Product();
                    break;
                case MRCP_SUB:
                    ++m_cursor;
                    value -= Product();
                    break;
                default:
                    value = Product();
                    break;
            }
        }
        return value;
    }

private:
    bool AtEnd() const { return m_cursor >= m_tokens.size(); }
    _MIXRATE_OPS Op() const { return m_tokens[m_cursor].op; }

    float Product()
    {
        float value = 0.0f;
        while (!AtEnd() && Op() != MRCP_RP)
        {
            switch (Op())
            {
                case MRCP_ADD:
                case MRCP_SUB:
                    return value;
                case MRCP_MUL:
                    ++m_cursor;
                    value *= Factor();
                    break;
                case MRCP_DIV: {
                    ++m_cursor;
                    const float denominator = Factor();
                    value = denominator == 0.0f ? 0.0f : value / denominator;
                    break;
                }
                default:
                    value = Factor();
                    break;
            }
        }
        return value;
    }

    float Factor()
    {
        if (AtEnd())
            return 0.0f;

        const auto token = m_tokens[m_cursor++];
        switch (token.op)
        {
            case MRCP_LP:
                return ReadGroup();
            case MRCP_INT:
                if (AtEnd() || Op() != MRCP_LP)
                    return 0.0f;
                ++m_cursor;
                return static_cast<float>(TruncateRate(ReadGroup()));
            case MRCP_NUMBER:
                return token.value;
            default:
                return ReadInput(token.op);
        }
    }

    float ReadGroup()
    {
        const auto value = Sum();
        if (!AtEnd() && Op() == MRCP_RP)
            ++m_cursor;
        return value;
    }

    float ReadInput(_MIXRATE_OPS op) const
    {
        switch (op)
        {
            case MRCP_MAXRATE: return m_values.maxRate;
            case MRCP_ITEM: return m_values.itemTotal;
            case MRCP_WING: return m_values.wingTotal;
            case MRCP_EXCELLENT: return m_values.excellentTotal;
            case MRCP_EQUIP: return m_values.equipmentTotal;
            case MRCP_SET: return m_values.setTotal;
            case MRCP_LEVEL1: return m_values.firstLevel;
            case MRCP_NONJEWELITEM: return m_values.nonJewelTotal;
            case MRCP_LUCKOPT: return m_values.lucky ? 25.0f : 0.0f;
            default: return 0.0f;
        }
    }

    std::span<const MIXRATE_TOKEN> m_tokens;
    const MixRateInputs& m_values;
    std::size_t m_cursor{};
};
}

inline float EvaluateMixRate(std::span<const SEASON3A::MIXRATE_TOKEN> tokens, const MixRateInputs& inputs)
{
    Detail::RateReader reader(tokens, inputs);
    return reader.Sum();
}
}

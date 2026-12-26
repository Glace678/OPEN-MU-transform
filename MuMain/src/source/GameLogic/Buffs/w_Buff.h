#pragma once

#include <cstdint>

class Buff;
using BuffPtr = std::shared_ptr<Buff>;
class Buff
{
public:
    static BuffPtr Make();
    Buff();
    virtual ~Buff();

public:
    Buff& operator=(const Buff& buff);

public:
    void RegisterBuff(eBuffState buffstate);
    void RegisterBuff(std::list<eBuffState> buffstate);
    void UnRegisterBuff(eBuffState buffstate);
    void UnRegisterBuff(std::list<eBuffState> buffstate);

    bool             isBuff();
    bool             isBuff(eBuffState buffstate);
    const eBuffState isBuff(std::list<eBuffState> buffstatelist);
    void             TokenBuff(eBuffState curbufftype);

public:
    const DWORD         GetBuffSize();
    const eBuffState    GetBuff(int iterindex);
    const DWORD         GetBuffCount(eBuffState buffstate);
    uint64_t            GetVersion() const { return m_version; }
    const BuffStateMap& GetBuffMap() const { return m_Buff; }
    void                ClearBuff();
    bool                IsEqualBuffType(IN int iBuffType, OUT wchar_t* szBuffName, size_t cchBuffName = MAX_TEXT_LENGTH);

public:
    BuffStateMap m_Buff;

private:
    uint64_t m_version = 0;
};

inline Buff& Buff::operator=(const Buff& buff)
{
    if (this != &buff)
    {
        m_Buff = buff.m_Buff;
        ++m_version;
    }
    return *this;
}

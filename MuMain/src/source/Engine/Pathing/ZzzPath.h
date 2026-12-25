#ifdef CSK_DEBUG_MAP_PATHFINDING
#define SHOW_PATH_INFO
extern bool g_bShowPath;
#endif  // CSK_DEBUG_MAP_PATHFINDING

#include <algorithm>
#include <cstdint>
#include <limits>
#include <math.h>
#include <vector>

class PATH
{
public:
    PATH();
    ~PATH();

public:
    void SetMapDimensions(int iWidth, int iHeight, WORD* pbyMap);

private:
    int   m_iWidth, m_iHeight;
    int   m_iSize;
    WORD* m_pbyMap;

private:
    int  m_iNumPath;
    BYTE m_xPath[MAX_COUNT_PATH];
    BYTE m_yPath[MAX_COUNT_PATH];

public:
    int   GetPath(void) { return (std::min<int>(m_iNumPath, MAX_PATH_FIND)); }
    BYTE* GetPathX(void) { return (m_xPath + MAX_COUNT_PATH - m_iNumPath); }
    BYTE* GetPathY(void) { return (m_yPath + MAX_COUNT_PATH - m_iNumPath); }

    int  GetIndex(int xPos, int yPos) { return (xPos + yPos * m_iWidth); }
    void GetXYPos(int iIndex, int* pxPos, int* pyPos)
    {
        *pxPos = iIndex % m_iWidth;
        *pyPos = iIndex / m_iWidth;
    }
    BOOL CheckXYPos(int xPos, int yPos) { return (xPos >= 0 && yPos >= 0 && xPos < m_iWidth && yPos < m_iHeight); }
    static int s_iDir[8][2];

private:
    struct OpenNode
    {
        int      cost;
        uint32_t insertionSeq;
        int      nodeIndex;
    };

    // Min-heap comparator for std::push_heap / std::pop_heap (returns true when lhs has lower priority).
    // Equal costs pop in FIFO insertion order to match the previous CBTree tie-breaking.
    static bool IsLowerPriority(const OpenNode& lhs, const OpenNode& rhs)
    {
        if (lhs.cost != rhs.cost)
        {
            return lhs.cost > rhs.cost;
        }
        return lhs.insertionSeq > rhs.insertionSeq;
    }

    static WORD StripNonBlockingWallFlags(WORD rawAttribute)
    {
        constexpr WORD kNonBlockingWallFlags = TW_ACTION | TW_HEIGHT | TW_CAMERA_UP;
        return static_cast<WORD>(rawAttribute & ~kNonBlockingWallFlags);
    }

    EPathNodeState*       m_pbyClosed;
    int                   m_iMinClosed, m_iMaxClosed;
    int*                  m_piCostToStart;
    int*                  m_pxPrev;
    int*                  m_pyPrev;
    std::vector<OpenNode> m_openNodes;
    uint32_t              m_nextOpenNodeSeq;

    void Clear(void);
    bool AddClearPos(int iIndex);
    void Init(void);
    void PushOpenNode(int nodeIndex, int cost);
    int  GetNewNodeToTest(void);

public:
    PATH(const PATH&)            = delete;
    PATH& operator=(const PATH&) = delete;

    bool FindPath(int xStart, int yStart, int xEnd, int yEnd, bool bErrorCheck, int iWall, bool Value,
                  float fDistance = 0.0f);

private:
    bool PrepareGoalNodes(int xEnd, int yEnd, bool bErrorCheck, int iWall, bool clearExactGoal, float goalDistance);
    void UpdateCostFromTestedNeighbors(int nodeIndex, int xTest, int yTest, bool isStartNode);
    bool ExpandWalkableNeighbors(int nodeIndex, int xTest, int yTest, int xEnd, int yEnd, int iWall);
    void SetEndNodes(bool bErrorCheck, int iWall, int xEnd, int yEnd, float fDistance);
    void MarkEndNodeIfValid(int x, int y, bool bErrorCheck, int iWall);
    int  CalculateCostToStartAddition(int xDir, int yDir);
    int  EstimateCostToGoal(int xStart, int yStart, int xNew, int yNew);
    bool GeneratePath(int xStart, int yStart, int xEnd, int yEnd);

#ifdef SHOW_PATH_INFO
public:
    BYTE GetClosedStatus(int iIndex) { return (m_pbyClosed[iIndex]); }
#endif  // SHOW_PATH_INFO
};

inline PATH::PATH()
{
    m_iWidth        = 0;
    m_iHeight       = 0;
    m_iSize         = 0;
    m_pbyMap        = NULL;
    m_iNumPath      = 0;
    m_pbyClosed     = NULL;
    m_iMinClosed    = MAX_INT_FORPATH;
    m_iMaxClosed    = -1;
    m_piCostToStart = NULL;
    m_pxPrev          = NULL;
    m_pyPrev          = NULL;
    m_nextOpenNodeSeq = 0;
    ZeroMemory(m_xPath, sizeof(m_xPath));
    ZeroMemory(m_yPath, sizeof(m_yPath));
}

inline PATH::~PATH()
{
    Clear();
}

inline void PATH::Clear(void)
{
    if (m_pbyClosed)
    {
        delete[] m_pbyClosed;
        m_pbyClosed = NULL;
    }
    if (m_piCostToStart)
    {
        delete[] m_piCostToStart;
        m_piCostToStart = NULL;
    }
    if (m_pxPrev)
    {
        delete[] m_pxPrev;
        m_pxPrev = NULL;
    }
    if (m_pyPrev)
    {
        delete[] m_pyPrev;
        m_pyPrev = NULL;
    }
    m_iWidth          = 0;
    m_iHeight         = 0;
    m_iSize           = 0;
    m_pbyMap          = NULL;
    m_iNumPath        = 0;
    m_iMinClosed      = MAX_INT_FORPATH;
    m_iMaxClosed      = -1;
    m_openNodes.clear();
    m_nextOpenNodeSeq = 0;
}

inline void PATH::SetMapDimensions(int iWidth, int iHeight, WORD* pbyMap)
{
    Clear();

    if (pbyMap == nullptr || iWidth <= 0 || iHeight <= 0 || iWidth > (std::numeric_limits<int>::max)() / iHeight)
    {
        return;
    }

    m_iWidth  = iWidth;
    m_iHeight = iHeight;
    m_pbyMap  = pbyMap;
    m_iSize   = m_iWidth * m_iHeight;

    m_pbyClosed     = new EPathNodeState[m_iSize];
    m_piCostToStart = new int[m_iSize];
    m_pxPrev        = new int[m_iSize];
    m_pyPrev        = new int[m_iSize];
    ZeroMemory(m_pbyClosed, static_cast<size_t>(m_iSize) * sizeof(EPathNodeState));
}

inline bool PATH::AddClearPos(int iIndex)
{
    if (iIndex < 0 || iIndex >= m_iSize)
    {
        return false;
    }

    m_iMinClosed = std::min<int>(iIndex, m_iMinClosed);
    m_iMaxClosed = std::max<int>(iIndex, m_iMaxClosed);

    return true;
}

inline void PATH::Init(void)
{
    // Always reset open-set state so an early exit in a prior search cannot leak stale nodes.
    m_openNodes.clear();
    m_nextOpenNodeSeq = 0;

    if (MAX_INT_FORPATH == m_iMinClosed)
    {
        return;
    }

    ZeroMemory(&(m_pbyClosed[m_iMinClosed]),
               static_cast<size_t>(m_iMaxClosed - m_iMinClosed + 1) * sizeof(EPathNodeState));
    m_iMinClosed = MAX_INT_FORPATH;
    m_iMaxClosed = -1;
}

inline void PATH::PushOpenNode(int nodeIndex, int cost)
{
    m_openNodes.push_back(OpenNode{cost, m_nextOpenNodeSeq++, nodeIndex});
    std::push_heap(m_openNodes.begin(), m_openNodes.end(), IsLowerPriority);
}

inline int PATH::GetNewNodeToTest(void)
{
    if (m_openNodes.empty())
    {
        return -1;
    }

    std::pop_heap(m_openNodes.begin(), m_openNodes.end(), IsLowerPriority);
    const int nodeIndex = m_openNodes.back().nodeIndex;
    m_openNodes.pop_back();
    return nodeIndex;
}

inline bool PATH::PrepareGoalNodes(int xEnd, int yEnd, bool bErrorCheck, int iWall, bool clearExactGoal,
                                   float goalDistance)
{
    if (goalDistance > 0.0f)
    {
        SetEndNodes(bErrorCheck, iWall, xEnd, yEnd, goalDistance);
        return true;
    }

    if (!CheckXYPos(xEnd, yEnd))
    {
        return false;
    }

    const int iEndIndex = GetIndex(xEnd, yEnd);
    if (clearExactGoal)
    {
        m_pbyMap[iEndIndex] = 0;
    }

    if (bErrorCheck && iWall <= StripNonBlockingWallFlags(m_pbyMap[iEndIndex]))
    {
        return false;
    }

    m_pbyClosed[iEndIndex] = PATH_END;
    return AddClearPos(iEndIndex);
}

inline void PATH::UpdateCostFromTestedNeighbors(int nodeIndex, int xTest, int yTest, bool isStartNode)
{
    m_piCostToStart[nodeIndex] = isStartNode ? 0 : MAX_INT_FORPATH;
    for (int i = 0; i < 8; i++)
    {
        const int xNear = xTest + s_iDir[i][0];
        const int yNear = yTest + s_iDir[i][1];
        if (!CheckXYPos(xNear, yNear))
        {
            continue;
        }
        const int iNearIndex = GetIndex(xNear, yNear);
        if (!(PATH_TESTED & m_pbyClosed[iNearIndex]))
        {
            continue;
        }
        const int iNewCost = m_piCostToStart[iNearIndex] + CalculateCostToStartAddition(s_iDir[i][0], s_iDir[i][1]);
        if (iNewCost < m_piCostToStart[nodeIndex])
        {
            m_piCostToStart[nodeIndex] = iNewCost;
            m_pxPrev[nodeIndex]        = xNear;
            m_pyPrev[nodeIndex]        = yNear;
        }
    }
    m_pbyClosed[nodeIndex] |= PATH_TESTED;
}

inline bool PATH::ExpandWalkableNeighbors(int nodeIndex, int xTest, int yTest, int xEnd, int yEnd, int iWall)
{
    for (int i = 0; i < 8; i++)
    {
        const int xNew = xTest + s_iDir[i][0];
        const int yNew = yTest + s_iDir[i][1];
        if (!CheckXYPos(xNew, yNew))
        {
            continue;
        }
        const int iNewIndex      = GetIndex(xNew, yNew);
        const int byMapAttribute = StripNonBlockingWallFlags(m_pbyMap[iNewIndex]);
        if ((PATH_INTESTLIST & m_pbyClosed[iNewIndex]) || iWall <= byMapAttribute)
        {
            continue;
        }
        const int iNewCost = m_piCostToStart[nodeIndex] + EstimateCostToGoal(xEnd, yEnd, xNew, yNew);
        PushOpenNode(iNewIndex, iNewCost);
        m_pbyClosed[iNewIndex] |= PATH_INTESTLIST;
        if (!AddClearPos(iNewIndex))
        {
            return false;
        }
        m_pxPrev[iNewIndex] = xTest;
        m_pyPrev[iNewIndex] = yTest;
    }
    return true;
}

inline bool PATH::FindPath(int xStart, int yStart, int xEnd, int yEnd, bool bErrorCheck, int iWall, bool Value,
                           float fDistance)
{
    if (!m_pbyMap || !m_pbyClosed || !m_piCostToStart || !m_pxPrev || !m_pyPrev || m_iWidth <= 0 || m_iHeight <= 0 ||
        m_iSize <= 0)
    {
        return false;
    }

    Init();

    if (xStart == 0 || yStart == 0 || !CheckXYPos(xStart, yStart))
    {
        return false;
    }

    const float goalDistance = (fDistance > 0.0f) ? fDistance : 0.0f;
    if (!PrepareGoalNodes(xEnd, yEnd, bErrorCheck, iWall, Value, goalDistance))
    {
        return false;
    }

    int iCostToGoalOfNearest = MAX_INT_FORPATH;
    int xNearest             = xStart;
    int yNearest             = yStart;

    const int iStartIndex = GetIndex(xStart, yStart);
    PushOpenNode(iStartIndex, 0);
    m_pbyClosed[iStartIndex] |= PATH_INTESTLIST;
    if (!AddClearPos(iStartIndex))
    {
        return false;
    }

    const int iMaxCount = bErrorCheck ? 500 : 50;
    for (int iCheckCount = iMaxCount; !m_openNodes.empty() && iCheckCount > 0; --iCheckCount)
    {
        int       xTest  = 0;
        int       yTest  = 0;
        const int iIndex = GetNewNodeToTest();
        if (iIndex == -1)
        {
            return false;
        }

        GetXYPos(iIndex, &xTest, &yTest);
        UpdateCostFromTestedNeighbors(iIndex, xTest, yTest, iCheckCount == iMaxCount);

        if (PATH_END & m_pbyClosed[iIndex])
        {
            m_openNodes.clear();
            return GeneratePath(xStart, yStart, xTest, yTest);
        }

        if (!ExpandWalkableNeighbors(iIndex, xTest, yTest, xEnd, yEnd, iWall))
        {
            return false;
        }

        if (!bErrorCheck)
        {
            const int iCostToGoal = EstimateCostToGoal(xEnd, yEnd, xTest, yTest);
            if (iCostToGoal < iCostToGoalOfNearest)
            {
                iCostToGoalOfNearest = iCostToGoal;
                xNearest             = xTest;
                yNearest             = yTest;
            }
        }
    }

    m_openNodes.clear();
    if (!bErrorCheck)
    {
        return GeneratePath(xStart, yStart, xNearest, yNearest);
    }

    return false;
}

inline void PATH::MarkEndNodeIfValid(int x, int y, bool bErrorCheck, int iWall)
{
    // An off-grid column can flatten to a valid index in the neighboring row.
    if (!CheckXYPos(x, y))
        return;

    const int index = GetIndex(x, y);
    if (bErrorCheck && iWall <= StripNonBlockingWallFlags(m_pbyMap[index]))
        return;

    m_pbyClosed[index] = PATH_END;
    AddClearPos(index);
}

inline void PATH::SetEndNodes(bool bErrorCheck, int iWall, int xEnd, int yEnd, float fDistance)
{
    const float clampedDistance = (fDistance > 0.0f) ? fDistance : 0.0f;
    const int   distance        = static_cast<int>(clampedDistance);
    for (int offsetY = -distance; offsetY <= distance; ++offsetY)
    {
        const int candidateY       = yEnd + offsetY;
        const int diamondHalfWidth = distance - abs(offsetY);
        for (int offsetX = -diamondHalfWidth; offsetX <= 0; ++offsetX)
        {
            MarkEndNodeIfValid(xEnd + offsetX, candidateY, bErrorCheck, iWall);
            MarkEndNodeIfValid(xEnd - offsetX, candidateY, bErrorCheck, iWall);
        }
        for (int offsetX = -distance; offsetX < -diamondHalfWidth; ++offsetX)
        {
            const int squaredDistance = offsetX * offsetX + offsetY * offsetY;
            if (static_cast<float>(sqrt(static_cast<float>(squaredDistance))) < clampedDistance)
            {
                MarkEndNodeIfValid(xEnd + offsetX, candidateY, bErrorCheck, iWall);
                MarkEndNodeIfValid(xEnd - offsetX, candidateY, bErrorCheck, iWall);
            }
        }
    }
}

inline int PATH::CalculateCostToStartAddition(int xDir, int yDir)
{
    return ((xDir == 0 || yDir == 0) ? FACTOR_PATH_DIST : FACTOR_PATH_DIST_DIAG);
}

inline int PATH::EstimateCostToGoal(int xStart, int yStart, int xNew, int yNew)
{
    int xDist = abs(xNew - xStart);
    int yDist = abs(yNew - yStart);
    if (xDist == 1 && yDist == 1)
    {
        yDist = 0;
    }

    return (abs(xDist - yDist) * FACTOR_PATH_DIST + std::min<int>(xDist, yDist) * FACTOR_PATH_DIST_DIAG + 1) * 3 / 4;
}

inline bool PATH::GeneratePath(int xStart, int yStart, int xEnd, int yEnd)
{
    int xCurrent = xEnd;
    int yCurrent = yEnd;
    for (m_iNumPath = 0; m_iNumPath < MAX_COUNT_PATH; m_iNumPath++)
    {
        m_xPath[(MAX_COUNT_PATH - 1) - m_iNumPath] = xCurrent;
        m_yPath[(MAX_COUNT_PATH - 1) - m_iNumPath] = yCurrent;

        if (xCurrent == xStart && yCurrent == yStart)
        {
            m_iNumPath++;
            return (true);
        }

        int iIndex = GetIndex(xCurrent, yCurrent);
        xCurrent   = m_pxPrev[iIndex];
        yCurrent   = m_pyPrev[iIndex];
    }

    return (false);
}

inline POINT MovePoint(EPathDirection direction, POINT position)
{
    switch (direction)
    {
        case EPathDirection::WEST:
            position.x--;
            position.y--;
            break;
        case EPathDirection::SOUTHWEST:
            position.y--;
            break;
        case EPathDirection::SOUTH:
            position.x++;
            position.y--;
            break;
        case EPathDirection::SOUTHEAST:
            position.x++;
            break;
        case EPathDirection::EAST:
            position.x++;
            position.y++;
            break;
        case EPathDirection::NORTHEAST:
            position.y++;
            break;
        case EPathDirection::NORTH:
            position.x--;
            position.y++;
            break;
        case EPathDirection::NORTHWEST:
            position.x--;
            break;
        case EPathDirection::UNDEFINED:
            break;
    }
    return position;
}
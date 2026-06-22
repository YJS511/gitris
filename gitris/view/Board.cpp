#define NOMINMAX
#include "Board.h"
#include "../GitrisCore.h"
#include <algorithm>
#include <string>
#include <vector>

namespace GitrisView {
namespace {

CRITICAL_SECTION g_viewLock;
bool             g_boardInitialized = false;
std::vector<Block> g_blocks;
int              g_nextCellIndex  = 0;
int              g_columns        = kDefaultColumns;
int              g_rows           = kDefaultRows;

int BoardCapacity() { return g_columns * g_rows; }

std::wstring DisplayActionText(const std::wstring& action) {
    if (action == L"ADD")  return L"생성";
    if (action == L"DEL")  return L"삭제";
    if (action == L"MOD")  return L"수정";
    if (action == L"REN-") return L"이름 변경 전";
    if (action == L"REN+") return L"이름 변경 후";
    return action;
}

void ScrollIfNeeded() {
    if (g_nextCellIndex < BoardCapacity()) return;
    g_blocks.erase(
        std::remove_if(g_blocks.begin(), g_blocks.end(),
                       [](const Block& b) { return b.row == 0; }),
        g_blocks.end());
    for (Block& b : g_blocks) --b.row;
    g_nextCellIndex -= g_columns;
}

} // namespace

namespace Detail {

void BoardInit() {
    if (!g_boardInitialized) {
        InitializeCriticalSection(&g_viewLock);
        g_boardInitialized = true;
    }
}

void BoardShutdown() {
    if (g_boardInitialized) {
        DeleteCriticalSection(&g_viewLock);
        g_boardInitialized = false;
    }
}

void BoardAddBlock(const Block& tpl) {
    EnterCriticalSection(&g_viewLock);
    ScrollIfNeeded();
    Block b  = tpl;
    b.col    = g_nextCellIndex % g_columns;
    b.row    = g_nextCellIndex / g_columns;
    g_blocks.push_back(b);
    ++g_nextCellIndex;
    LeaveCriticalSection(&g_viewLock);
}

void BoardClear() {
    EnterCriticalSection(&g_viewLock);
    g_blocks.clear();
    g_nextCellIndex = 0;
    LeaveCriticalSection(&g_viewLock);
}

void BoardReflow() {
    int cap = BoardCapacity();
    if (cap <= 0) { g_blocks.clear(); g_nextCellIndex = 0; return; }
    if (static_cast<int>(g_blocks.size()) > cap)
        g_blocks.erase(g_blocks.begin(), g_blocks.end() - cap);
    for (size_t i = 0; i < g_blocks.size(); ++i) {
        g_blocks[i].col = static_cast<int>(i) % g_columns;
        g_blocks[i].row = static_cast<int>(i) / g_columns;
    }
    g_nextCellIndex = static_cast<int>(g_blocks.size());
}

BoardSnapshot SnapshotBoardState() {
    BoardSnapshot s;
    EnterCriticalSection(&g_viewLock);
    s.blocks  = g_blocks;
    s.columns = g_columns;
    s.rows    = g_rows;
    LeaveCriticalSection(&g_viewLock);
    return s;
}

bool TryGetBlockAt(int mx, int my, Block* out) {
    EnterCriticalSection(&g_viewLock);
    for (auto it = g_blocks.rbegin(); it != g_blocks.rend(); ++it) {
        int x = kGridLeft + it->col * kCell;
        int y = kGridTop  + (g_rows - 1 - it->row) * kCell;
        if (mx >= x && mx < x + kTileSize && my >= y && my < y + kTileSize) {
            *out = *it;
            LeaveCriticalSection(&g_viewLock);
            return true;
        }
    }
    LeaveCriticalSection(&g_viewLock);
    return false;
}

COLORREF ColorForChange(DWORD action, int plus, int minus) {
    if (action == FILE_ACTION_ADDED)   return RGB(55,  185, 105);
    if (action == FILE_ACTION_REMOVED) return RGB(225,  78,  72);
    if (action == FILE_ACTION_RENAMED_OLD_NAME ||
        action == FILE_ACTION_RENAMED_NEW_NAME)  return RGB(230, 180, 55);
    if (minus > plus)  return RGB(190,  95, 220);
    if (plus  > minus) return RGB( 70, 170, 225);
    return RGB(90, 135, 235);
}

TileKind TileKindForChange(DWORD action, int plus, int minus) {
    if (action == FILE_ACTION_ADDED)   return TileKind::Add;
    if (action == FILE_ACTION_REMOVED) return TileKind::Delete;
    if (action == FILE_ACTION_RENAMED_OLD_NAME ||
        action == FILE_ACTION_RENAMED_NEW_NAME)  return TileKind::Rename;
    if (plus > 0 && minus > 0)         return TileKind::Mixed;
    return TileKind::Modify;
}

int  GetColumns() { return g_columns; }
int  GetRows()    { return g_rows;    }

void BoardResize(int columns, int rows) {
    EnterCriticalSection(&g_viewLock);
    g_columns = columns;
    g_rows    = rows;
    BoardReflow();
    LeaveCriticalSection(&g_viewLock);
}

int BoardWidth()  { return g_columns * kCell + kGridLeft * 2; }
int BoardHeight() { return kHeaderHeight + g_rows * kCell;    }

} // namespace Detail
} // namespace GitrisView

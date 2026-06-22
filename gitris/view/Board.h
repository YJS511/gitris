#pragma once
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>

// Board: owns block data, the view lock, and all layout logic.
// Shared by Renderer, InfoPanel, and SettingsPanel via Detail functions.

namespace GitrisView {

// Layout constants shared across all view/ modules.
constexpr int kHeaderHeight   = 24;
constexpr int kDefaultColumns = 4;
constexpr int kDefaultRows    = 12;
constexpr int kMinColumns     = 2;
constexpr int kMaxColumns     = 8;
constexpr int kMinRows        = 6;
constexpr int kMaxRows        = 20;
constexpr int kCell           = 32;
constexpr int kGridLeft       = 0;
constexpr int kGridTop        = kHeaderHeight;
constexpr int kTileSize       = 32;
constexpr COLORREF kTileTransparentColor = RGB(255, 0, 255);

enum class TileKind { Add=0, Modify=1, Delete=2, Rename=3, Mixed=4, Count=5 };

struct Block {
    int  col = 0, row = 0;
    COLORREF     color    = RGB(80, 140, 240);
    std::wstring label;
    TileKind     kind     = TileKind::Modify;
    unsigned long long eventId = 0;
    std::wstring timestamp, path;
    int plus = 0, minus = 0;
    bool isDirectory = false;
};

namespace Detail {

struct BoardSnapshot { std::vector<Block> blocks; int columns; int rows; };

void BoardInit();
void BoardShutdown();

// Add a block (auto-scrolls when board is full). Thread-safe.
void         BoardAddBlock(const Block& tpl);
// Clear all blocks. Thread-safe.
void         BoardClear();
// Reassign col/row for every block after a resize.
void         BoardReflow();
// Return a thread-safe copy of the current board state for rendering.
BoardSnapshot SnapshotBoardState();
// Find the topmost block at the given mouse coordinates.
bool          TryGetBlockAt(int mx, int my, Block* out);
// Format a block's event metadata as a display string.
std::wstring  BlockDetailText(const Block& b);

COLORREF ColorForChange(DWORD action, int plus, int minus);
TileKind TileKindForChange(DWORD action, int plus, int minus);

int  GetColumns();
int  GetRows();
// Atomically update columns + rows and reflow blocks (thread-safe).
void BoardResize(int columns, int rows);
int  BoardWidth();
int  BoardHeight();

} // namespace Detail
} // namespace GitrisView

#pragma once
#define NOMINMAX
#include <windows.h>
#include "Board.h"

namespace GitrisView::Detail {
    void ShowBlockDetailPanel(HWND owner, const Block& b);
}

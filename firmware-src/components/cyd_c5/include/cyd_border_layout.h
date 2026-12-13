/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>

enum { CYD_EDGE_TOP, CYD_EDGE_RIGHT, CYD_EDGE_BOTTOM, CYD_EDGE_LEFT };

static inline unsigned cyd_border_slot(unsigned count, unsigned edge, int x, int width) {
    if (count == 4) return edge;
    const bool right = edge == CYD_EDGE_RIGHT || (edge != CYD_EDGE_LEFT && x >= width / 2);
    if (count == 3) return edge == CYD_EDGE_TOP ? 0 : 1 + right;
    return count == 2 && right;
}

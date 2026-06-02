#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <limits>
#include <queue>

/// 栅格数据轻量视图
struct RasterView {
    const float* data;
    int width;
    int height;
    float nodata;
    bool has_nodata;

    bool inBounds(int row, int col) const {
        return row >= 0 && row < height && col >= 0 && col < width;
    }

    float at(int row, int col) const {
        return data[row * width + col];
    }

    bool isValid(int row, int col) const {
        if (!inBounds(row, col)) return false;
        if (!has_nodata) return true;
        return data[row * width + col] != nodata;
    }
};

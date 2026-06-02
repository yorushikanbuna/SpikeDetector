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

/// 双圈窗口提取结果
struct CircleWindow {
    std::vector<float> inner_values;
    std::vector<float> outer_values;
    int inner_total;
    int outer_total;

    double innerValidRatio() const {
        return inner_total > 0 ? (double)inner_values.size() / inner_total : 0.0;
    }
    double outerValidRatio() const {
        return outer_total > 0 ? (double)outer_values.size() / outer_total : 0.0;
    }
};

/// 提取双圈窗口像素（内圆 + 外环，无间隙）
inline CircleWindow extractWindow(const RasterView& raster,
                                   int centerRow, int centerCol,
                                   int rInner, int rOuter) {
    CircleWindow w{};
    w.inner_total = 0;
    w.outer_total = 0;

    int maxRadius = rInner + rOuter;
    double rInnerSq = (double)rInner * rInner;
    double rOuterSq = (double)(rInner + rOuter) * (rInner + rOuter);

    for (int dr = -maxRadius; dr <= maxRadius; ++dr) {
        for (int dc = -maxRadius; dc <= maxRadius; ++dc) {
            int row = centerRow + dr;
            int col = centerCol + dc;
            if (!raster.inBounds(row, col)) continue;

            double distSq = dr * dr + dc * dc;

            if (distSq <= rInnerSq) {
                w.inner_total++;
                if (raster.isValid(row, col)) {
                    w.inner_values.push_back(raster.at(row, col));
                }
            } else if (distSq <= rOuterSq) {
                w.outer_total++;
                if (raster.isValid(row, col)) {
                    w.outer_values.push_back(raster.at(row, col));
                }
            }
        }
    }
    return w;
}

/// 计算数组最大值
inline float vecMax(const std::vector<float>& v) {
    if (v.empty()) return -std::numeric_limits<float>::max();
    float m = v[0];
    for (float x : v) if (x > m) m = x;
    return m;
}

/// 计算数组最小值
inline float vecMin(const std::vector<float>& v) {
    if (v.empty()) return std::numeric_limits<float>::max();
    float m = v[0];
    for (float x : v) if (x < m) m = x;
    return m;
}

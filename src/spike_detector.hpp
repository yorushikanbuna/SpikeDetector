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

// MSVC 兼容 snprintf
#if defined(_MSC_VER) && _MSC_VER < 1900
#define snprintf _snprintf
#endif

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
            if (!raster.isValid(row, col)) continue;

            double distSq = dr * dr + dc * dc;

            if (distSq <= rInnerSq) {
                w.inner_total++;
                w.inner_values.push_back(raster.at(row, col));
            } else if (distSq <= rOuterSq) {
                w.outer_total++;
                w.outer_values.push_back(raster.at(row, col));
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

// Math constant for MSVC compatibility
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/// 单个检出点
struct DetectedPoint {
    int row, col;
    double altitude;
    double height;
    std::vector<double> poly_x;
    std::vector<double> poly_y;
};

/// 合并后的尖刺结果
struct SpikeResult {
    std::vector<int> rows, cols;
    double center_x, center_y;
    double altitude;
    double height;
    std::vector<double> poly_x;
    std::vector<double> poly_y;
};

/// 生成内圆 Polygon 顶点（N=16 边正多边形，自动闭合：17 个顶点）
inline void buildCirclePolygon(DetectedPoint& p, int rInner, const double* geo, int N = 16) {
    p.poly_x.reserve(N + 1);
    p.poly_y.reserve(N + 1);
    for (int i = 0; i <= N; ++i) {
        double angle = 2.0 * M_PI * i / N;
        double dx = rInner * std::cos(angle);
        double dy = rInner * std::sin(angle);
        p.poly_x.push_back(geo[0] + (p.col + dx) * geo[1] + (p.row + dy) * geo[2]);
        p.poly_y.push_back(geo[3] + (p.col + dx) * geo[4] + (p.row + dy) * geo[5]);
    }
}

/// 全图滑动窗口检测尖刺
inline std::vector<DetectedPoint> detectSpikes(
    const RasterView& raster,
    int rInner, int rOuter,
    float threshold, double minValidRatio,
    const double* geo)
{
    std::vector<DetectedPoint> results;
    int maxRadius = rInner + rOuter;

    for (int row = maxRadius; row < raster.height - maxRadius; ++row) {
        for (int col = maxRadius; col < raster.width - maxRadius; ++col) {
            if (!raster.isValid(row, col)) continue;

            CircleWindow w = extractWindow(raster, row, col, rInner, rOuter);
            if (w.innerValidRatio() < minValidRatio) continue;
            if (w.outerValidRatio() < minValidRatio) continue;
            if (w.inner_values.empty() || w.outer_values.empty()) continue;

            float inner_max = vecMax(w.inner_values);
            float outer_max = vecMax(w.outer_values);
            if (inner_max - outer_max <= threshold) continue;

            std::vector<float> combined;
            combined.reserve(w.inner_values.size() + w.outer_values.size());
            combined.insert(combined.end(), w.inner_values.begin(), w.inner_values.end());
            combined.insert(combined.end(), w.outer_values.begin(), w.outer_values.end());
            float altitude = vecMin(combined);
            double height = inner_max - altitude;

            DetectedPoint p;
            p.row = row;
            p.col = col;
            p.altitude = altitude;
            p.height = height;
            buildCirclePolygon(p, rInner, geo);
            results.push_back(p);
        }
    }
    return results;
}

/// 8-邻接判断
inline bool isAdjacent(const DetectedPoint& a, const DetectedPoint& b) {
    int dr = std::abs(a.row - b.row);
    int dc = std::abs(a.col - b.col);
    return dr <= 1 && dc <= 1 && (dr + dc > 0);
}

/// 连通分量标记（BFS，8-邻接）
inline std::vector<std::vector<int>> findConnectedComponents(
    const std::vector<DetectedPoint>& points)
{
    int n = (int)points.size();
    std::vector<bool> visited(n, false);
    std::vector<std::vector<int>> components;

    for (int i = 0; i < n; ++i) {
        if (visited[i]) continue;

        std::vector<int> comp;
        std::queue<int> q;
        q.push(i);
        visited[i] = true;

        while (!q.empty()) {
            int cur = q.front(); q.pop();
            comp.push_back(cur);

            for (int j = 0; j < n; ++j) {
                if (visited[j]) continue;
                if (isAdjacent(points[cur], points[j])) {
                    visited[j] = true;
                    q.push(j);
                }
            }
        }
        components.push_back(comp);
    }
    return components;
}

/// 凸包 Union 近似：收集组内所有顶点，计算凸包
inline void mergeComponent(const std::vector<DetectedPoint>& points,
                            const std::vector<int>& indices,
                            SpikeResult& result) {
    std::vector<double> all_x, all_y;
    for (int idx : indices) {
        auto& p = points[idx];
        all_x.insert(all_x.end(), p.poly_x.begin(), p.poly_x.end());
        all_y.insert(all_y.end(), p.poly_y.begin(), p.poly_y.end());
    }

    result.altitude = points[indices[0]].altitude;
    result.height = points[indices[0]].height;
    double sum_x = 0, sum_y = 0;
    int count = 0;
    for (int idx : indices) {
        auto& p = points[idx];
        result.rows.push_back(p.row);
        result.cols.push_back(p.col);
        sum_x += p.col;
        sum_y += p.row;
        count++;
        if (p.altitude < result.altitude) result.altitude = p.altitude;
        if (p.height > result.height) result.height = p.height;
    }
    result.center_x = sum_x / count;
    result.center_y = sum_y / count;

    int n = (int)all_x.size();
    if (n < 3) {
        result.poly_x = all_x;
        result.poly_y = all_y;
        return;
    }

    // Graham Scan
    int pivot = 0;
    for (int i = 1; i < n; ++i) {
        if (all_y[i] < all_y[pivot] || (all_y[i] == all_y[pivot] && all_x[i] < all_x[pivot]))
            pivot = i;
    }

    std::vector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    double px = all_x[pivot], py = all_y[pivot];
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (a == pivot) return true;
        if (b == pivot) return false;
        double angle_a = std::atan2(all_y[a] - py, all_x[a] - px);
        double angle_b = std::atan2(all_y[b] - py, all_x[b] - px);
        if (std::abs(angle_a - angle_b) < 1e-12)
            return (all_x[a]-px)*(all_x[a]-px) + (all_y[a]-py)*(all_y[a]-py)
                 < (all_x[b]-px)*(all_x[b]-px) + (all_y[b]-py)*(all_y[b]-py);
        return angle_a < angle_b;
    });

    std::vector<int> hull;
    for (int idx : order) {
        while (hull.size() >= 2) {
            int b = hull.back();
            int a = hull[hull.size() - 2];
            double cross = (all_x[b] - all_x[a]) * (all_y[idx] - all_y[a])
                         - (all_y[b] - all_y[a]) * (all_x[idx] - all_x[a]);
            if (cross <= 0) hull.pop_back();
            else break;
        }
        hull.push_back(idx);
    }

    result.poly_x.reserve(hull.size() + 1);
    result.poly_y.reserve(hull.size() + 1);
    for (int idx : hull) {
        result.poly_x.push_back(all_x[idx]);
        result.poly_y.push_back(all_y[idx]);
    }
    result.poly_x.push_back(all_x[hull[0]]);
    result.poly_y.push_back(all_y[hull[0]]);
}

/// 合并邻近检出点：8-邻接连通分量 + 凸包 Union
inline std::vector<SpikeResult> mergeAdjacent(
    const std::vector<DetectedPoint>& points)
{
    auto comps = findConnectedComponents(points);
    std::vector<SpikeResult> results;
    for (auto& comp : comps) {
        SpikeResult r;
        mergeComponent(points, comp, r);
        results.push_back(r);
    }
    return results;
}

// ===== 字节序工具 =====

inline void writeBigEndianInt32(FILE* f, int32_t v) {
    uint32_t raw;
    std::memcpy(&raw, &v, 4);
    uint32_t test = 1;
    bool isLittle = (*(uint8_t*)&test == 1);
    if (isLittle) {
        raw = ((raw & 0x0000FFFF) << 16) | ((raw & 0xFFFF0000) >> 16);
        raw = ((raw & 0x00FF00FF) << 8)  | ((raw & 0xFF00FF00) >> 8);
    }
    std::fwrite(&raw, 4, 1, f);
}

inline void writeLittleEndianInt32(FILE* f, int32_t v) {
    std::fwrite(&v, 4, 1, f);
}

inline void writeLittleEndianDouble(FILE* f, double v) {
    std::fwrite(&v, 8, 1, f);
}

// ===== CSV 输出 =====

inline bool writeCsv(const std::string& path, const std::vector<SpikeResult>& spikes) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    std::fprintf(f, "Name,Type,Altitude,Height,Color,Spec\n");
    for (size_t i = 0; i < spikes.size(); ++i) {
        auto& s = spikes[i];
        std::fprintf(f, "障碍物_%zu,Obstacle,%.10f,%.10f,#00FBFF,\n",
            i + 1, s.altitude, s.height);
    }
    std::fclose(f);
    return true;
}

// ===== Shapefile 输出（多边形） =====

inline bool writeShapefile(const std::string& basePath,
                            const std::vector<SpikeResult>& spikes) {
    std::string shpPath = basePath + ".shp";
    std::string shxPath = basePath + ".shx";
    std::string dbfPath = basePath + ".dbf";

    FILE* shp = std::fopen(shpPath.c_str(), "wb");
    FILE* shx = std::fopen(shxPath.c_str(), "wb");
    FILE* dbf = std::fopen(dbfPath.c_str(), "wb");
    if (!shp || !shx || !dbf) {
        if (shp) std::fclose(shp);
        if (shx) std::fclose(shx);
        if (dbf) std::fclose(dbf);
        return false;
    }

    double bbox[4] = {0, 0, 0, 0};
    if (!spikes.empty()) {
        bbox[0] = spikes[0].poly_x[0];
        bbox[1] = spikes[0].poly_y[0];
        bbox[2] = bbox[0];
        bbox[3] = bbox[1];
        for (auto& s : spikes) {
            for (size_t i = 0; i < s.poly_x.size(); ++i) {
                if (s.poly_x[i] < bbox[0]) bbox[0] = s.poly_x[i];
                if (s.poly_x[i] > bbox[2]) bbox[2] = s.poly_x[i];
                if (s.poly_y[i] < bbox[1]) bbox[1] = s.poly_y[i];
                if (s.poly_y[i] > bbox[3]) bbox[3] = s.poly_y[i];
            }
        }
    }

    int32_t numRecords = (int32_t)spikes.size();

    // SHP 文件头（100 字节）
    writeBigEndianInt32(shp, 9994);
    for (int i = 0; i < 5; i++) writeBigEndianInt32(shp, 0);
    writeBigEndianInt32(shp, 0); // 文件长度占位
    writeLittleEndianInt32(shp, 1000);
    writeLittleEndianInt32(shp, 5); // Polygon
    writeLittleEndianDouble(shp, bbox[0]);
    writeLittleEndianDouble(shp, bbox[1]);
    writeLittleEndianDouble(shp, bbox[2]);
    writeLittleEndianDouble(shp, bbox[3]);
    for (int i = 0; i < 4; i++) writeLittleEndianDouble(shp, 0.0);

    // SHX 文件头（100 字节）
    writeBigEndianInt32(shx, 9994);
    for (int i = 0; i < 5; i++) writeBigEndianInt32(shx, 0);
    writeBigEndianInt32(shx, 0); // 占位
    writeLittleEndianInt32(shx, 1000);
    writeLittleEndianInt32(shx, 5);
    writeLittleEndianDouble(shx, bbox[0]);
    writeLittleEndianDouble(shx, bbox[1]);
    writeLittleEndianDouble(shx, bbox[2]);
    writeLittleEndianDouble(shx, bbox[3]);
    for (int i = 0; i < 4; i++) writeLittleEndianDouble(shx, 0.0);

    int32_t recordStart = 50; // 以 16-bit 字为单位
    int recordNum = 0;

    for (const auto& s : spikes) {
        recordNum++;
        int numVertices = (int)s.poly_x.size();
        int contentWords = 4 + 8*4 + 4 + 4 + 4 + numVertices * 16; // 字节
        contentWords /= 2; // 转为 16-bit 字

        writeBigEndianInt32(shx, recordStart);
        writeBigEndianInt32(shx, contentWords);

        writeBigEndianInt32(shp, recordNum); // 记录编号
        writeBigEndianInt32(shp, contentWords);

        writeLittleEndianInt32(shp, 5); // Polygon
        double pbbox[4] = {s.poly_x[0], s.poly_y[0], s.poly_x[0], s.poly_y[0]};
        for (int i = 0; i < numVertices; ++i) {
            if (s.poly_x[i] < pbbox[0]) pbbox[0] = s.poly_x[i];
            if (s.poly_x[i] > pbbox[2]) pbbox[2] = s.poly_x[i];
            if (s.poly_y[i] < pbbox[1]) pbbox[1] = s.poly_y[i];
            if (s.poly_y[i] > pbbox[3]) pbbox[3] = s.poly_y[i];
        }
        writeLittleEndianDouble(shp, pbbox[0]);
        writeLittleEndianDouble(shp, pbbox[1]);
        writeLittleEndianDouble(shp, pbbox[2]);
        writeLittleEndianDouble(shp, pbbox[3]);
        writeLittleEndianInt32(shp, 1);
        writeLittleEndianInt32(shp, numVertices);
        writeLittleEndianInt32(shp, 0);
        for (int i = 0; i < numVertices; ++i) {
            writeLittleEndianDouble(shp, s.poly_x[i]);
            writeLittleEndianDouble(shp, s.poly_y[i]);
        }

        recordStart += 4 + contentWords;
    }

    // 回填文件长度
    long shpEnd = std::ftell(shp);
    std::fseek(shp, 24, SEEK_SET);
    writeBigEndianInt32(shp, (int32_t)(shpEnd / 2));
    std::fseek(shp, shpEnd, SEEK_SET);

    long shxEnd = std::ftell(shx);
    std::fseek(shx, 24, SEEK_SET);
    writeBigEndianInt32(shx, (int32_t)(shxEnd / 2));
    std::fseek(shx, shxEnd, SEEK_SET);

    // ===== DBF =====
    int numFields = 6;
    struct FieldDef { const char* name; char type; int len; int dec; };
    FieldDef fields[] = {
        {"Name",     'C', 32,  0},
        {"Type",     'C', 32,  0},
        {"Altitude", 'N', 31, 10},
        {"Height",   'N', 31, 10},
        {"Color",    'C', 32,  0},
        {"Spec",     'C', 193, 0},
    };

    int headerLen = 32 + numFields * 32 + 1;
    int recordLen = 1; // 删除标记字节
    for (int i = 0; i < numFields; i++) recordLen += fields[i].len;

    uint8_t dbfHeader[32] = {};
    dbfHeader[0] = 0x03;
    dbfHeader[1] = 126; dbfHeader[2] = 6; dbfHeader[3] = 2;
    std::memcpy(dbfHeader + 4, &numRecords, 4);
    int16_t hdrLen16 = (int16_t)headerLen;
    std::memcpy(dbfHeader + 8, &hdrLen16, 2);
    int16_t recLen16 = (int16_t)recordLen;
    std::memcpy(dbfHeader + 10, &recLen16, 2);
    std::fwrite(dbfHeader, 32, 1, dbf);

    for (int i = 0; i < numFields; i++) {
        uint8_t fd[32] = {};
        std::strncpy((char*)fd, fields[i].name, 10);
        fd[11] = fields[i].type;
        fd[16] = (uint8_t)fields[i].len;
        fd[17] = (uint8_t)fields[i].dec;
        std::fwrite(fd, 32, 1, dbf);
    }
    uint8_t term = 0x0D;
    std::fwrite(&term, 1, 1, dbf);

    int id = 0;
    char buf[256];
    for (const auto& s : spikes) {
        id++;
        uint8_t del = ' ';
        std::fwrite(&del, 1, 1, dbf);

        snprintf(buf, sizeof(buf), "障碍物_%d", id);
        int len = (int)std::strlen(buf);
        std::fwrite(buf, 1, len, dbf);
        for (int j = len; j < 32; j++) std::fputc(' ', dbf);

        const char* typeStr = "Obstacle";
        len = (int)std::strlen(typeStr);
        std::fwrite(typeStr, 1, len, dbf);
        for (int j = len; j < 32; j++) std::fputc(' ', dbf);

        snprintf(buf, sizeof(buf), "%.10f", s.altitude);
        len = (int)std::strlen(buf);
        std::fwrite(buf, 1, len, dbf);
        for (int j = len; j < 31; j++) std::fputc(' ', dbf);

        snprintf(buf, sizeof(buf), "%.10f", s.height);
        len = (int)std::strlen(buf);
        std::fwrite(buf, 1, len, dbf);
        for (int j = len; j < 31; j++) std::fputc(' ', dbf);

        const char* colorStr = "#00FBFF";
        len = (int)std::strlen(colorStr);
        std::fwrite(colorStr, 1, len, dbf);
        for (int j = len; j < 32; j++) std::fputc(' ', dbf);

        for (int j = 0; j < 193; j++) std::fputc(' ', dbf);
    }

    std::fclose(shp);
    std::fclose(shx);
    std::fclose(dbf);

    // 写 .prj 文件（声明 EPSG:4326 坐标系）
    std::string prjPath = basePath + ".prj";
    FILE* prj = std::fopen(prjPath.c_str(), "w");
    if (prj) {
        std::fprintf(prj, "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563,AUTHORITY[\"EPSG\",\"7030\"]],AUTHORITY[\"EPSG\",\"6326\"]],PRIMEM[\"Greenwich\",0,AUTHORITY[\"EPSG\",\"8901\"]],UNIT[\"degree\",0.0174532925199433,AUTHORITY[\"EPSG\",\"9122\"]],AUTHORITY[\"EPSG\",\"4326\"]]\n");
        std::fclose(prj);
    }

    // 写 .cpg 文件（声明 DBF 编码为 UTF-8，解决中文乱码）
    std::string cpgPath = basePath + ".cpg";
    FILE* cpg = std::fopen(cpgPath.c_str(), "w");
    if (cpg) {
        std::fprintf(cpg, "UTF-8\n");
        std::fclose(cpg);
    }

    return true;
}

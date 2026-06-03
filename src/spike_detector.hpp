#pragma once

#include <vector>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <limits>
#include <queue>
#include <map>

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
struct SquareWindow {
    std::vector<float> inner_values;   // r_inner × r_inner 方块内有效像素
    std::vector<float> outer_values;   // 方块外围 r_outer 宽的边框有效像素
    int inner_total;   // = r_inner * r_inner
    int outer_total;   // = (r_inner+2*r_outer)^2 - r_inner^2

    double innerValidRatio() const {
        return inner_total > 0 ? (double)inner_values.size() / inner_total : 0.0;
    }
    double outerValidRatio() const {
        return outer_total > 0 ? (double)outer_values.size() / outer_total : 0.0;
    }
};

/// 提取方块窗口像素（内方 + 外围边框，无间隙）
/// (r0,c0) 为内方块的左上角
inline SquareWindow extractWindow(const RasterView& raster,
                                   int r0, int c0, int rInner, int rOuter) {
    SquareWindow w{};
    w.inner_total = rInner * rInner;
    int outerSize = rInner + 2 * rOuter;
    w.outer_total = outerSize * outerSize - w.inner_total;
    w.inner_values.reserve(w.inner_total);
    w.outer_values.reserve(w.outer_total);

    for (int r = r0 - rOuter; r < r0 + rInner + rOuter; ++r) {
        for (int c = c0 - rOuter; c < c0 + rInner + rOuter; ++c) {
            if (!raster.isValid(r, c)) continue;
            float v = raster.at(r, c);
            bool inInner = (r >= r0 && r < r0 + rInner && c >= c0 && c < c0 + rInner);
            if (inInner) {
                w.inner_values.push_back(v);
            } else {
                w.outer_values.push_back(v);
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

/// 单个检出点（像素级）
struct DetectedPoint {
    int row, col;
    double altitude;
    double height;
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

/// 全图滑动方块窗口检测尖刺
/// (r,c) 为 r_inner×r_inner 内方块的左上角，逐像素滑动
inline std::vector<DetectedPoint> detectSpikes(
    const RasterView& raster,
    int rInner, int rOuter,
    float threshold, double minValidRatio,
    const double* /*geo*/)
{
    std::vector<DetectedPoint> results;
    int maxBorder = rInner + rOuter;

    for (int r = rOuter; r + rInner + rOuter <= raster.height; ++r) {
        for (int c = rOuter; c + rInner + rOuter <= raster.width; ++c) {
            SquareWindow w = extractWindow(raster, r, c, rInner, rOuter);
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
            p.row = r;
            p.col = c;
            p.altitude = altitude;
            p.height = height;
            results.push_back(p);
        }
    }
    return results;
}

/// 方块合并：像素掩码 → 连通分量 → 像素轮廓
inline std::vector<SpikeResult> mergeAdjacent(
    const std::vector<DetectedPoint>& points, int rInner,
    int rasterW, int rasterH, const double* geo)
{
    if (points.empty()) return {};

    // 构建掩码
    size_t totalPx = (size_t)rasterH * rasterW;
    std::vector<bool> spikeMask(totalPx, false);
    for (auto& p : points)
        for (int dr = 0; dr < rInner; ++dr)
            for (int dc = 0; dc < rInner; ++dc)
                spikeMask[(p.row + dr) * rasterW + (p.col + dc)] = true;

    const int big = 100000;
    std::vector<SpikeResult> results;
    std::vector<bool> visited(totalPx, false);

    for (int r = 0; r < rasterH; ++r) {
        for (int c = 0; c < rasterW; ++c) {
            int idx = r * rasterW + c;
            if (!spikeMask[idx] || visited[idx]) continue;

            // BFS
            std::vector<std::pair<int,int>> compPixels;
            std::queue<int> q; q.push(idx); visited[idx] = true;
            while (!q.empty()) {
                int ci = q.front(); q.pop();
                int cr = ci / rasterW, cc = ci % rasterW;
                compPixels.push_back({cr, cc});
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        if (dr == 0 && dc == 0) continue;
                        int nr = cr + dr, nc = cc + dc;
                        if (nr < 0 || nr >= rasterH || nc < 0 || nc >= rasterW) continue;
                        int nIdx = nr * rasterW + nc;
                        if (spikeMask[nIdx] && !visited[nIdx]) {
                            visited[nIdx] = true; q.push(nIdx);
                        }
                    }
                }
            }

            // 计算该分量的独立属性（找与此分量重叠的检出方块）
            SpikeResult sr;
            sr.altitude = 1e30; sr.height = 0;
            for (auto& p : points) {
                for (int dr = 0; dr < rInner; ++dr) {
                    for (int dc = 0; dc < rInner; ++dc) {
                        int pi = (p.row + dr) * rasterW + (p.col + dc);
                        if (spikeMask[pi] && visited[pi]) {
                            if (p.altitude < sr.altitude) sr.altitude = p.altitude;
                            if (p.height > sr.height) sr.height = p.height;
                            goto nextPoint;
                        }
                    }
                }
                nextPoint:;
            }
            sr.center_x = sr.center_y = 0;

            std::map<uint64_t, uint64_t> edgeMap;
            for (auto& [cr, cc] : compPixels) {
                auto addEdge = [&](int r0, int c0, int r1, int c1, int nr, int nc) {
                    int nIdx = nr * rasterW + nc;
                    bool inSet = (nr >= 0 && nr < rasterH && nc >= 0 && nc < rasterW && spikeMask[nIdx]);
                    if (!inSet) edgeMap[(uint64_t)r0 * big + c0] = (uint64_t)r1 * big + c1;
                };
                addEdge(cr, cc, cr, cc+1, cr-1, cc);
                addEdge(cr, cc+1, cr+1, cc+1, cr, cc+1);
                addEdge(cr+1, cc+1, cr+1, cc, cr+1, cc);
                addEdge(cr+1, cc, cr, cc, cr, cc-1);
            }

            if (!edgeMap.empty()) {
                uint64_t start = edgeMap.begin()->first;
                uint64_t cur = start;
                do {
                    int gr = (int)(cur / big), gc = (int)(cur % big);
                    sr.poly_x.push_back(geo[0] + gc*geo[1] + gr*geo[2]);
                    sr.poly_y.push_back(geo[3] + gc*geo[4] + gr*geo[5]);
                    cur = edgeMap[cur];
                } while (cur != start);
                sr.poly_x.push_back(sr.poly_x[0]);
                sr.poly_y.push_back(sr.poly_y[0]);
            }
            results.push_back(sr);
        }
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
        std::fprintf(f, "障碍物_%zu,building,%.10f,%.10f,#00FBFF,NULL\n",
            i + 1, s.altitude, s.height);
    }
    std::fclose(f);
    return true;
}

// ===== Shapefile 输出（多边形） =====

inline bool writeShapefile(const std::string& basePath,
                            const std::vector<SpikeResult>& spikes,
                            const std::string& epsg = "4326") {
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

        const char* typeStr = "building";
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

        // Spec: "NULL"
        const char* specStr = "NULL";
        int specLen = (int)std::strlen(specStr);
        std::fwrite(specStr, 1, specLen, dbf);
        for (int j = specLen; j < 193; j++) std::fputc(' ', dbf);
    }

    std::fclose(shp);
    std::fclose(shx);
    std::fclose(dbf);

    // 写 .prj 文件（EPSG 代码，QGIS/ArcGIS 可直接识别）
    std::string prjPath = basePath + ".prj";
    FILE* prj = std::fopen(prjPath.c_str(), "w");
    if (prj) {
        std::fprintf(prj, "EPSG:%s\n", epsg.c_str());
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

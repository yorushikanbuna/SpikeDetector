# 尖刺检测程序 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 实现基于双圈滑动窗口的 DSM 尖刺检测程序，输入 GeoTIFF (EPSG:4326)，输出 Polygon Shapefile + CSV。

**Architecture:** Header-only 核心算法库 (`spike_detector.hpp`) + CLI 前端 (`spike_detect_cli.cpp`) + 测试 DSM 生成器 (`dsm_generator.cpp`)。仅依赖 libtiff (FetchContent)。

**Tech Stack:** C++17, libtiff (FetchContent), CMake 3.16+

---

## 已实现任务

### Task 1 ✅ CMakeLists.txt
- FetchContent 自动下载 libtiff (tiff-4.6.0)
- 目标: spike_detector_hdr (INTERFACE), spike_detect, dsm_generator, test_spike_detector
- 链接目标: TIFF::tiff (非 TIFF::TIFF)
- SHA256: 88b3979e6d5c7e32b50d7ec72fb15af724f6ab2cbf7e10880c360a77e4b5d99a
- 添加了 cmake_policy(SET CMP0135 NEW) 和 /utf-8 MSVC 选项

### Task 2 ✅ RasterView
- 栅格数据轻量视图: data, width, height, nodata, has_nodata
- 方法: inBounds(), at(), isValid()
- 测试: test_raster_view_bounds, test_raster_view_nodata, test_raster_view_no_nodata

### Task 3 ✅ 双圈窗口提取 + 统计
- CircleWindow 结构: inner_values, outer_values, inner_total, outer_total, innerValidRatio(), outerValidRatio()
- extractWindow(): 内圆 (distSq ≤ rInnerSq) + 外环 (rInnerSq < distSq ≤ rOuterSq)，无间隙
- vecMax(), vecMin() 统计函数
- 测试: test_extract_window_basic, test_extract_window_nodata, test_vec_max_min

### Task 4 ✅ 核心检测 + Polygon + 连通分量合并
- DetectedPoint 结构: row, col, altitude, height, poly_x, poly_y
- SpikeResult 结构: rows, cols, center_x, center_y, altitude, height, poly_x, poly_y
- buildCirclePolygon(): N=16边 → 17个闭合顶点，geotransform转WGS84
- detectSpikes(): 滑动窗口，判据 max(inner)-max(outer)>threshold，altitude=min(combined)，height=inner_max-altitude
- isAdjacent(): 8-邻接判断
- findConnectedComponents(): BFS连通分量
- mergeComponent(): Graham Scan凸包Union
- mergeAdjacent(): 入口函数
- M_PI宏兼容MSVC
- 测试: test_detect_spikes_basic, test_detect_spikes_no_spike, test_detect_spikes_edge_skip, test_merge_adjacent_basic, test_merge_adjacent_combine, test_find_components_empty

### Task 5 ✅ Shapefile + CSV 输出
- 字节序工具: writeBigEndianInt32(), writeLittleEndianInt32(), writeLittleEndianDouble()
- writeCsv(): Name,Type,Altitude,Height,Color,Spec — Name="Obstacle_N", Color="#00FBFF"
- writeShapefile(): Polygon SHP+SHX+DBF，DBF字段 Name(C,32),Type(C,32),Altitude(N,31,10),Height(N,31,10),Color(C,32),Spec(C,193)
- snprintf MSVC兼容
- 测试: test_csv_write, test_shapefile_write

### Task 6 ✅ CLI 前端
- spike_detect_cli.cpp: 参数解析 + TIFF读取 + 检测 + 输出
- 参数: --input, --output, --r-inner, --r-outer, --threshold, --min-valid
- TIFF读取: TIFFReadScanline, TIFFTAG_GDAL_NODATA, ModelTransformationTag(34264)
- 流程: detectSpikes → mergeAdjacent → writeCsv + writeShapefile

### Task 7 ✅ DSM 生成器
- dsm_generator.cpp: 200x200, EPSG:4326, 8个高斯尖刺
- geotransform: lon=116.0, lat=39.0, 分辨率0.00001°/pixel
- 通过libtiff写入GeoTIFF

---

## 待实现任务

### Task 8: 集成测试 — 端到端验证

- [ ] **Step 1: 用生成的 DSM 运行检测**

```bash
cd F:/ClaudeProj/SpikeDetector/build && ./Release/spike_detect.exe --input ../dsm.tif --output ../spike_result
```
期望：检测到约 6 个尖刺。

- [ ] **Step 2: 验证输出文件存在**

```bash
ls -la F:/ClaudeProj/SpikeDetector/spike_result.*
```
期望：.shp, .shx, .dbf, .csv 4个文件均存在。

- [ ] **Step 3: 验证 CSV 内容**

```bash
cat F:/ClaudeProj/SpikeDetector/spike_result.csv
```
期望：表头 + 约6行数据，Name=Obstacle_1..6，Color=#00FBFF。

- [ ] **Step 4: 降低阈值测试**

```bash
cd F:/ClaudeProj/SpikeDetector/build && ./Release/spike_detect.exe --input ../dsm.tif --output ../spike_result_low --threshold 15
```
期望：输出 > 6 个尖刺。

- [ ] **Step 5: 提交**

```bash
git add -A && git commit -m "test: 端到端集成测试"
```

### Task 9: 回归测试

- [ ] **Step 1: 运行单元测试**

```bash
cd F:/ClaudeProj/SpikeDetector/build && cmake --build . --target test_spike_detector && ./Release/test_spike_detector.exe
```
期望：所有11个测试通过。

- [ ] **Step 2: 运行 ctest**

```bash
cd F:/ClaudeProj/SpikeDetector/build && ctest
```

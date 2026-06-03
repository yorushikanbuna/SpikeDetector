# 尖刺检测程序 实现计划

> 状态：全部 9 个任务已完成 ✅

**Goal:** 实现基于双圈滑动窗口的 DSM 尖刺检测程序。

**Architecture:** Header-only 核心算法库 (`spike_detector.hpp`) + CLI 前端 (`spike_detect_cli.cpp`) + 测试 DSM 生成器 (`dsm_generator.cpp`)。

**Tech Stack:** C++17, libtiff (FetchContent), CMake 3.16+, MSVC/GCC/Clang

---

## 提交历史

| 提交 | 说明 |
|------|------|
| `e54fd75` | docs: 设计文档定稿 |
| `e538bf6` | feat: CMakeLists.txt 项目骨架 |
| `861c472` | feat: RasterView 栅格视图及测试 |
| `dc37848` | feat: 双圈窗口提取及统计函数 |
| `785224b` | feat: 核心检测、连通分量合并、凸包Union |
| `9c02c6a` | feat: Shapefile 和 CSV 输出函数 |
| `9ad33b6` | feat: spike_detect CLI 前端 |
| `0d7f613` | feat: 测试 DSM 生成器 |
| `5019207` | docs: 恢复实现计划文档 |
| `f0bc460` | chore: .gitignore |
| `5cae251` | fix: GeoTransform/Name/extractWindow/SHP/rowsCols |
| `f838e7d` | chore: 清理旧注释 |
| `75bfe76` | fix: .tfw .prj .cpg 图层对齐和中文乱码 |
| `0f5adb8` | refactor: Polygon 改为像素轮廓 |
| `0642e25` | chore: 更新 .gitignore |
| `5f5224d` | chore: 测试输出移至 test_output/ |

## 当前状态

### 已完成功能
- [x] CMake 构建系统（FetchContent 自动获取 libtiff）
- [x] RasterView 栅格视图
- [x] extractWindow 双圈窗口提取（内圆+外环，无间隙）
- [x] detectSpikes 滑动窗口检测
- [x] findConnectedComponents 8-邻接连通分量
- [x] buildPixelOutline 像素外轮廓 Polygon
- [x] mergeAdjacent 邻近合并
- [x] writeShapefile SHP 输出（Polygon, EPSG:4326, .prj/.cpg）
- [x] writeCsv CSV 输出
- [x] CLI 参数解析 + TIFF 读写
- [x] DSM 生成器（EPSG:4326, .tfw）
- [x] 11 项单元测试 + ctest

### 测试结果
- 单元测试：11/11 通过
- ctest：1/1 通过
- 集成测试：阈值 40m → 3 尖刺，阈值 15m → 8 尖刺
- 输出文件：.shp/.shx/.dbf/.prj/.cpg/.csv/.tfw 齐全

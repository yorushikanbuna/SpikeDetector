# SpikeDetector — DSM 尖刺检测工具

从 DSM（数字地表模型）GeoTIFF 中检测类似避雷针、烟囱等局部突出物（"尖刺"）。使用双圈滑动窗口算法，输出 ESRI Shapefile（Polygon，EPSG:4326）+ CSV。

## 目录结构

```
SpikeDetector/
├── README.md
├── CMakeLists.txt
├── .gitignore
├── src/
│   ├── spike_detector.hpp      # 核心算法库（header-only）
│   ├── spike_detect_cli.cpp     # 命令行工具
│   └── dsm_generator.cpp        # 测试 DSM 生成器
├── test/
│   └── test_spike_detector.cpp  # 单元测试（11 项）
├── test_output/                 # 测试输入/输出
│   ├── dsm/                     # 测试 DSM + 世界文件
│   ├── result_default/          # 默认阈值(40m)检测结果
│   └── result_th15/             # 低阈值(15m)检测结果
├── docs/
│   └── superpowers/
│       ├── specs/   # 设计文档
│       └── plans/   # 实现计划
└── build/                       # CMake 构建目录（gitignore）
```

## 依赖与构建

### 唯一外部依赖

- **libtiff**（通过 CMake FetchContent 自动下载编译，无需手动安装）
- C++17 编译器（MSVC 2019+ / GCC 8+ / Clang 7+）
- CMake 3.16+

### 构建

```bash
mkdir build && cd build
cmake ..
cmake --build . --config Release
```

## 快速开始

### 1. 生成测试 DSM

```bash
./build/Release/dsm_generator.exe test_output/dsm/dsm.tif
```

生成 200×200 像素 GeoTIFF（EPSG:4326），散布 8 个高斯尖刺（6 高 + 2 低），同时生成 `.tfw` 世界文件用于 GIS 定位。

### 2. 运行检测

```bash
./build/Release/spike_detect.exe \
    --input test_output/dsm/dsm.tif \
    --output test_output/result_default/spike_result

# 指定输出坐标系
./build/Release/spike_detect.exe \
    --input test_output/dsm/dsm.tif \
    --output test_output/result_default/spike_result \
    --epsg 3857
```

## 命令行参数

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `--input` | path | 必填 | 输入 DSM GeoTIFF（EPSG:4326） |
| `--output` | path | `spike_result` | 输出文件基础名 |
| `--r-inner` | int | 2 | 搜索窗口半径（像素） |
| `--r-outer` | int | 3 | 外围一圈宽度（像素） |
| `--threshold` | float | 40.0 | 判定阈值（米） |
| `--min-valid` | float | 0.5 | 窗口有效像素最低比例 |
| `--epsg` | string | 4326 | 输出坐标系 EPSG 代码 |

## 算法原理

### 双圈几何模型

```
        中心像素
          │
    ┌─────┴─────┐
    │  搜索窗口  │  ← 内圆 (r_inner): 捕获尖刺顶部
    │  (内圆)   │
    └─────┬─────┘
          │
    ┌─────┴─────┐
    │  外围一圈  │  ← 外环 (r_outer): 捕获基准面
    │  (外环)   │
    └───────────┘
```

- **搜索窗口（内圆）**：以当前像素为圆心、r_inner 为半径的实心圆
- **外围一圈（外环）**：紧贴内圆的环形区域，宽度 r_outer
- 无间隙，外环直接邻接内圆

### 检测判据

```
max(内圆) - max(外环) > threshold  →  尖刺
```

### 属性计算

- **Altitude** = min(内圆 ∪ 外环) — 基准面高程
- **Height** = max(内圆) − Altitude — 尖刺相对高度

### 邻近合并

同一尖刺在相邻像素上可能被多次检出。使用 8-邻接连通分量标记，合并后的 Polygon 为所有检出像素的外轮廓。

## 输出格式

每次运行生成 6 个文件：

| 文件 | 说明 |
|------|------|
| `.shp` | Polygon 几何（检出像素外轮廓，EPSG:4326） |
| `.shx` | 空间索引 |
| `.dbf` | 属性表 |
| `.prj` | 坐标系声明（默认 EPSG:4326，通过 `--epsg` 指定） |
| `.cpg` | 编码声明（UTF-8） |
| `.csv` | 文本结果（同 DBF 字段） |

### DBF / CSV 字段

| 字段 | 类型 | 长度 | 说明 |
|------|------|------|------|
| Name | String | 32 | `障碍物_1`, `障碍物_2`, ... |
| Type | String | 32 | `building` |
| Altitude | Real | 31.10 | 基准面高程 (m) |
| Height | Real | 31.10 | 尖刺高度 (m) |
| Color | String | 32 | `#00FBFF` |
| Spec | String | 193 | `NULL` |

## 运行测试

```bash
# 单元测试
cmake --build . --target test_spike_detector
./Debug/test_spike_detector.exe

# 或用 ctest
ctest -C Debug -R spike_detector
```

## 在 QGIS 中查看

1. 打开 `test_output/dsm/dsm.tif`（通过 `.tfw` 自动定位）
2. 打开 `test_output/result_default/spike_result.shp`（通过 `.prj` 识别 CRS）
3. 两个图层应在地理位置上正确叠加

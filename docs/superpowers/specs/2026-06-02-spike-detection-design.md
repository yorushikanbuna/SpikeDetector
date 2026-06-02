# 尖刺检测程序设计文档

## 概述

从 DSM（数字地表模型）GeoTIFF 中检测类似避雷针的局部突出物（尖刺）。使用双圈滑动窗口算法：内圆（搜索窗口）捕获尖刺顶部高程，外环（外围一圈）捕获周围基准面高程，两者差异超过阈值则判定为凸出点。输出为 ESRI Shapefile（Polygon 几何，EPSG:4326）。

## 技术选型

- **语言**：C++17
- **外部依赖**：libtiff（唯一第三方库，用于读写 GeoTIFF）
- **构建系统**：CMake 3.16+
- **输入要求**：DSM GeoTIFF 坐标系为 EPSG:4326（WGS84 经纬度），geotransform 直接输出经纬度坐标

## 项目结构

```
SpikeDetector/
├── CMakeLists.txt
├── src/
│   ├── spike_detector.hpp      # 核心算法库（header-only）
│   ├── spike_detect_cli.cpp     # CLI 前端
│   └── dsm_generator.cpp        # 测试 DSM 生成器
└── test/
    └── test_spike_detector.cpp  # 单元测试
```

## 架构设计

### 核心库 `spike_detector.hpp`

Header-only 库，包含以下组件：

- `RasterView`：栅格数据轻量视图（指针 + 宽高），提供边界检查的像素访问
- `WindowExtractor`：从栅格中提取指定窗口内的像素值列表
- `SpikeDetector`：核心检测算法，参数化配置
- `SpikeMerger`：连通分量合并 + Polygon Union

核心库不依赖 libtiff，只处理内存中的 float 数组，便于单元测试。

### CLI 前端 `spike_detect_cli.cpp`

负责：
1. 解析命令行参数
2. 通过 libtiff 读取 GeoTIFF（像素数据 + geotransform + NoData 标签）
3. 构造 `RasterView` 传递给核心库
4. 将检测结果写入 Shapefile（含 Polygon 几何 + DBF 属性表）

### DSM 生成器 `dsm_generator.cpp`

独立工具，生成测试用 GeoTIFF（EPSG:4326）：
- 200×200 像素平面（高程 0），geotransform 输出经纬度坐标（如 lon=116.0, lat=39.0，分辨率 ~0.00001°/pixel）
- 散布 8 个高斯尖刺，高度 45-100m，σ 1.0-2.0 像素
  - 其中 6 个为明显尖刺（diff > 40m），2 个为低矮突起（diff < 40m，用于验证阈值过滤）
- 叠加高斯噪声（σ=0.3m）
- 通过 libtiff 写入 GeoTIFF（含 geotransform 和 NoData 标签）

## 数据流

```
GeoTIFF → libtiff 读取 → float* 栅格 + geotransform + nodata
  → RasterView 封装
  → 逐像素滑动窗口（跳过边缘和无效像素）
    → 提取内圆像素 → 计算统计量
    → 提取外环像素 → 计算统计量
    → 判据: max(内圆) - max(外环) > threshold
    → 计算 Altitude = min(内圆 ∪ 外环)
    → 计算 Height = max(内圆) - Altitude
  → 候选尖刺列表
  → 连通分量合并（相邻检出点归为一组）
    → 组内各检出点的内圆 Polygon 做几何 Union
    → 合并后属性：Altitude = 组内 min(Altitude), Height = 组内 max(Height)
  → Shapefile 输出（EPSG:4326 + DBF 属性表）
```

## 双圈几何模型

从中心像素向外，分为两个区域：

```
区域1：0 ~ r_inner（搜索窗口 / 内圆，实心圆）
        ↓ 用于计算 max(内圆)，参与 Altitude 的 min 计算
区域2：r_inner ~ r_inner + r_outer（外围一圈 / 外环，环形区域）
        ↓ 用于计算 max(外环)，参与 Altitude 的 min 计算
```

- 搜索窗口（内圆）捕获尖刺顶部高程
- 外围一圈（外环）紧贴内圆，捕获周围基准面高程

## 检测判据与计算

### 判据

```
max(内圆) - max(外环) > threshold  →  凸出点（尖刺）
```

### Altitude（基准面高程）

```
Altitude = min(内圆有效像素 ∪ 外环有效像素)
```

取搜索窗口和外围一圈中所有有效像素的最低值，作为该处基准面高程。

### Height（尖刺相对高度）

```
Height = max(内圆) - Altitude
```

尖刺顶部相对于基准面的高度。

## CLI 参数

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `--input` | string | 必填 | 输入 DSM 文件路径（GeoTIFF） |
| `--output` | string | `spike_result` | 输出 Shapefile 基础名 |
| `--r-inner` | int | 2 | 搜索窗口半径（像素） |
| `--r-outer` | int | 3 | 外围一圈宽度（像素） |
| `--threshold` | float | 40.0 | 判定阈值（米） |
| `--min-valid` | float | 0.5 | 窗口有效像素最低比例 |

## 输出格式

### Shapefile（`spike_result.shp/.shx/.dbf`）

**几何类型**：Polygon（搜索窗口/内圆的像素边界框投影到地理坐标后的多边形）

**坐标系**：EPSG:4326（WGS84 经纬度）

**DBF 属性表字段**：

| 字段 | DBF类型 | 长度 | 精度 | 说明 |
|------|---------|------|------|------|
| Name | String (C) | 32 | 0 | `障碍物_1`, `障碍物_2`, ... 自增编号 |
| Type | String (C) | 32 | 0 | 固定值 `Obstacle` |
| Altitude | Real (N) | 31 | 10 | 基准面高程 = min(内圆 ∪ 外环) |
| Height | Real (N) | 31 | 10 | 尖刺高度 = max(内圆) − Altitude |
| Color | String (C) | 32 | 0 | 固定颜色值，默认 `#00FBFF` |
| Spec | String (C) | 193 | 0 | 预留字段，默认空字符串 |

**Polygon 生成规则**：单个检出点以中心像素为圆心、r_inner 为半径生成正 N 边形近似圆形。若多个相邻检出点被合并为一组，则取组内所有内圆 Polygon 的几何 Union 作为输出多边形。所有顶点通过 geotransform 转换为 WGS84 经纬度坐标。

### CSV（`spike_result.csv`）

同时输出 CSV 便于查看，包含与 DBF 相同的字段。

## 边界与异常处理

### 边缘处理
滑动窗口超出 DSM 边界（窗口半径范围内的像素不完整）时，直接跳过该像素。

### NoData 处理
- 从 TIFF 标签 `GDAL_NODATA` 读取 NoData 值
- 窗口内统计时排除 NoData 像素
- 有效像素占比低于 `--min-valid` 则跳过该位置
- Altitude 的 min 计算同样仅使用有效像素

### 邻近尖刺合并（连通分量 + Union）

同一物理尖刺在相邻像素上可能被多次检出，需合并：

1. **连通分量标记**：所有候选检出点，8-邻接（上下左右+对角线）的归为同一个连通分量，无需额外参数
2. **几何合并**：组内每个检出点已有一个内圆 Polygon（正 N 边形），将所有内圆 Polygon 做几何 Union，得到该组的合并 Polygon
3. **属性合并**：
   - Altitude = 组内所有检出点的 min(Altitude)（取最低基准面）
   - Height = 组内所有检出点的 max(Height)（取最高突出值）
   - Name 按组合并后重新编号（`障碍物_1`, `障碍物_2`, ...）

## 测试策略

### DSM 生成器验证
生成已知尖刺位置和高度，确认生成器输出正确。

### 检测算法单元测试
- 构造小型栅格（50×50），手动放置已知尖刺
- 验证：正确检出 / 无尖刺区域不误报 / 邻近合并正确
- 边界像素跳过逻辑正确
- NoData 跳过逻辑正确
- Altitude 和 Height 计算正确

### 集成测试
- 用 DSM 生成器生成测试文件
- 运行 `spike_detect` 检测
- 验证输出 Shapefile 几何和属性正确

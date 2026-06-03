/// spike_detect_cli.cpp — 尖刺检测命令行工具
#include "spike_detector.hpp"
#include <tiffio.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

/// 直接解析 TIFF 二进制 IFD 目录读取 GeoTIFF geotransform
/// 不依赖 libtiff 标签注册，跨平台零额外依赖
static bool readGeoTiffFromFile(const char* path, double geo[6]) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;

    // 读 TIFF 头：字节序 + 魔数 + 首个 IFD 偏移
    uint8_t hdr[8];
    if (std::fread(hdr, 1, 8, f) != 8) { std::fclose(f); return false; }
    bool little = (hdr[0] == 0x49 && hdr[1] == 0x49);
    bool big    = (hdr[0] == 0x4D && hdr[1] == 0x4D);
    if ((!little && !big) || hdr[2] != 42 || hdr[3] != 0) { std::fclose(f); return false; }

    auto read16 = [&]() -> uint16_t {
        uint8_t b[2]; std::fread(b,1,2,f);
        if (little) return b[0] | (b[1]<<8);
        else        return (b[0]<<8) | b[1];
    };
    auto read32 = [&]() -> uint32_t {
        uint8_t b[4]; std::fread(b,1,4,f);
        if (little) return b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
        else        return (b[0]<<24)|(b[1]<<16)|(b[2]<<8)|b[3];
    };
    auto read64 = [&]() -> uint64_t {
        uint32_t lo = read32(), hi = read32();
        if (little) return lo | ((uint64_t)hi << 32);
        else        return ((uint64_t)lo << 32) | hi;
    };

    // 跳到第一个 IFD
    uint32_t ifdOff = little ? (hdr[4]|(hdr[5]<<8)|(hdr[6]<<16)|(hdr[7]<<24))
                             : ((hdr[4]<<24)|(hdr[5]<<16)|(hdr[6]<<8)|hdr[7]);
    std::fseek(f, (long)ifdOff, SEEK_SET);

    uint16_t nEntries = read16();
    double pixScale[3] = {0}, tiePoint[6] = {0};
    bool hasScale = false, hasTie = false, hasTrans = false;
    double trans[16] = {0};

    for (uint16_t i = 0; i < nEntries; i++) {
        uint16_t tag  = read16();
        uint16_t type = read16();
        uint32_t count = read32();
        uint32_t valOff = read32();
        long curPos = std::ftell(f);

        if (tag == 33550 && type == 12 && count >= 3) {  // ModelPixelScaleTag
            std::fseek(f, (long)valOff, SEEK_SET);
            for (uint32_t j = 0; j < 3 && j < count; j++) {
                uint64_t raw = read64();
                double d;
                std::memcpy(&d, &raw, 8);
                pixScale[j] = d;
            }
            hasScale = true;
        } else if (tag == 33922 && type == 12 && count >= 6) {  // ModelTiepointTag
            std::fseek(f, (long)valOff, SEEK_SET);
            for (uint32_t j = 0; j < 6 && j < count; j++) {
                uint64_t raw = read64();
                double d;
                std::memcpy(&d, &raw, 8);
                tiePoint[j] = d;
            }
            hasTie = true;
        } else if (tag == 34264 && type == 12 && count == 16) {  // ModelTransformationTag
            std::fseek(f, (long)valOff, SEEK_SET);
            for (int j = 0; j < 16; j++) {
                uint64_t raw = read64();
                double d;
                std::memcpy(&d, &raw, 8);
                trans[j] = d;
            }
            hasTrans = true;
        }
        std::fseek(f, curPos, SEEK_SET);
    }
    std::fclose(f);

    if (hasScale && hasTie) {
        geo[0] = tiePoint[3] - tiePoint[0] * pixScale[0];
        geo[1] = pixScale[0];  geo[2] = 0;
        geo[3] = tiePoint[4] - tiePoint[1] * pixScale[1];
        geo[4] = 0;  geo[5] = -pixScale[1];
        return true;
    } else if (hasTrans) {
        geo[0] = trans[3];  geo[1] = trans[0];  geo[2] = trans[1];
        geo[3] = trans[7];  geo[4] = trans[4];  geo[5] = trans[5];
        return true;
    }
    return false;
}

struct Params {
    std::string input;
    std::string output = "spike_result";
    int rInner = 2;
    int rOuter = 3;
    float threshold = 40.0f;
    double minValidRatio = 0.5;
    std::string epsg = "4326";
};

bool parseArgs(int argc, char* argv[], Params& p) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--input") == 0 && i + 1 < argc)
            p.input = argv[++i];
        else if (std::strcmp(argv[i], "--output") == 0 && i + 1 < argc)
            p.output = argv[++i];
        else if (std::strcmp(argv[i], "--r-inner") == 0 && i + 1 < argc)
            p.rInner = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--r-outer") == 0 && i + 1 < argc)
            p.rOuter = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--threshold") == 0 && i + 1 < argc)
            p.threshold = (float)std::atof(argv[++i]);
        else if (std::strcmp(argv[i], "--min-valid") == 0 && i + 1 < argc)
            p.minValidRatio = std::atof(argv[++i]);
        else if (std::strcmp(argv[i], "--epsg") == 0 && i + 1 < argc)
            p.epsg = argv[++i];
        else {
            std::fprintf(stderr, "Unknown parameter: %s\n", argv[i]);
            return false;
        }
    }
    if (p.input.empty()) {
        std::printf("Usage: spike_detect --input <dsm.tif> [options]\n");
        std::printf("  --input <path>      Input DSM TIFF file (required, EPSG:4326)\n");
        std::printf("  --output <name>     Output base name (default: spike_result)\n");
        std::printf("  --r-inner <int>     Search window radius in pixels (default: 2)\n");
        std::printf("  --r-outer <int>     Outer ring width in pixels (default: 3)\n");
        std::printf("  --threshold <float> Detection threshold in meters (default: 40.0)\n");
        std::printf("  --min-valid <float> Minimum valid pixel ratio (default: 0.5)\n");
        std::printf("  --epsg <code>       Output CRS EPSG code (default: 4326)\n");
        return false;
    }
    return true;
}

int main(int argc, char* argv[]) {
    Params p;
    if (!parseArgs(argc, argv, p)) return 1;

    TIFF* tif = TIFFOpen(p.input.c_str(), "r");
    if (!tif) {
        std::fprintf(stderr, "Cannot open file: %s\n", p.input.c_str());
        return 1;
    }

    uint32_t width, height;
    TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &width);
    TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &height);
    std::printf("DSM size: %d x %d\n", width, height);

    std::vector<float> buffer(width * height);
    for (uint32_t row = 0; row < height; ++row) {
        if (TIFFReadScanline(tif, buffer.data() + row * width, row, 0) < 0) {
            std::fprintf(stderr, "Failed to read row %d\n", row);
            TIFFClose(tif);
            return 1;
        }
    }

    float nodata = -9999.0f;
    bool hasNodata = true;

    // Geotransform: 原生解析 TIFF IFD → GeoTIFF ASCII 描述 → 默认
    double geo[6] = {0, 1, 0, 0, 0, 1};
    if (!readGeoTiffFromFile(p.input.c_str(), geo)) {
        char* ds = nullptr;
        if (TIFFGetField(tif, TIFFTAG_IMAGEDESCRIPTION, &ds))
            sscanf(ds, "geo:%lf,%lf,%lf,%lf,%lf,%lf", &geo[0],&geo[1],&geo[2],&geo[3],&geo[4],&geo[5]);
    }
    std::printf("GeoTransform: [%.6f, %.6f, %.6f, %.6f, %.6f, %.6f]\n",
        geo[0], geo[1], geo[2], geo[3], geo[4], geo[5]);
    TIFFClose(tif);

    RasterView raster{buffer.data(), (int)width, (int)height, nodata, hasNodata};

    std::printf("Detecting... (rInner=%d, rOuter=%d, threshold=%.1f)\n",
        p.rInner, p.rOuter, p.threshold);

    auto candidates = detectSpikes(raster, p.rInner, p.rOuter,
                                    p.threshold, p.minValidRatio, geo);
    std::printf("Candidate points: %zu\n", candidates.size());

    auto spikes = mergeAdjacent(candidates, p.rInner, (int)width, (int)height, geo);
    std::printf("Merged spikes: %zu\n", spikes.size());

    std::string csvPath = p.output + ".csv";
    if (writeCsv(csvPath, spikes)) {
        std::printf("CSV output: %s (%zu records)\n", csvPath.c_str(), spikes.size());
    } else {
        std::fprintf(stderr, "CSV write failed\n");
    }

    if (writeShapefile(p.output, spikes, p.epsg)) {
        std::printf("Shapefile output: %s.shp/shx/dbf (%zu records)\n", p.output.c_str(), spikes.size());
    } else {
        std::fprintf(stderr, "Shapefile write failed\n");
    }

    if (!spikes.empty()) {
        std::printf("\nResults:\n");
        std::printf("%-12s %12s %10s\n", "Name", "Altitude", "Height");
        for (size_t i = 0; i < spikes.size(); ++i) {
            auto& s = spikes[i];
            std::printf("障碍物_%-3zu %12.4f %10.4f\n", i + 1, s.altitude, s.height);
        }
    }

    return 0;
}

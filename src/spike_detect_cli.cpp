/// spike_detect_cli.cpp — 尖刺检测命令行工具
#include "spike_detector.hpp"
#include <tiffio.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct Params {
    std::string input;
    std::string output = "spike_result";
    int rInner = 2;
    int rOuter = 3;
    float threshold = 40.0f;
    double minValidRatio = 0.5;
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
    bool hasNodata = false;
    char* nodataText = nullptr;
    if (TIFFGetField(tif, TIFFTAG_GDAL_NODATA, &nodataText)) {
        nodata = (float)std::atof(nodataText);
        hasNodata = true;
        std::printf("NoData value: %.1f\n", nodata);
    }

    // Geotransform from ModelTransformationTag (34264)
    double geo[6] = {0, 1, 0, 0, 0, 1};
    uint16_t modelCount = 0;
    double* modelTrans = nullptr;
    if (TIFFGetField(tif, 34264, &modelCount, &modelTrans) && modelCount == 16) {
        geo[0] = modelTrans[3];
        geo[1] = modelTrans[0];
        geo[2] = modelTrans[1];
        geo[3] = modelTrans[7];
        geo[4] = modelTrans[4];
        geo[5] = modelTrans[5];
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

    auto spikes = mergeAdjacent(candidates);
    std::printf("Merged spikes: %zu\n", spikes.size());

    std::string csvPath = p.output + ".csv";
    if (writeCsv(csvPath, spikes)) {
        std::printf("CSV output: %s (%zu records)\n", csvPath.c_str(), spikes.size());
    } else {
        std::fprintf(stderr, "CSV write failed\n");
    }

    if (writeShapefile(p.output, spikes)) {
        std::printf("Shapefile output: %s.shp/shx/dbf (%zu records)\n", p.output.c_str(), spikes.size());
    } else {
        std::fprintf(stderr, "Shapefile write failed\n");
    }

    if (!spikes.empty()) {
        std::printf("\nResults:\n");
        std::printf("%-12s %12s %10s\n", "Name", "Altitude", "Height");
        for (size_t i = 0; i < spikes.size(); ++i) {
            auto& s = spikes[i];
            std::printf("Obstacle_%-3zu %12.4f %10.4f\n", i + 1, s.altitude, s.height);
        }
    }

    return 0;
}

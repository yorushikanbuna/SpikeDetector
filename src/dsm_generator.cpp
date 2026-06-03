/// dsm_generator.cpp — Generate test DSM GeoTIFF (EPSG:4326)
#include <tiffio.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <cmath>
#include <random>
#include <algorithm>

void placeSpike(std::vector<float>& data, int w, int h,
                double cx, double cy, double height_m, double sigma) {
    int x0 = (std::max)(0, (int)(cx - 3 * sigma));
    int x1 = (std::min)(w - 1, (int)(cx + 3 * sigma));
    int y0 = (std::max)(0, (int)(cy - 3 * sigma));
    int y1 = (std::min)(h - 1, (int)(cy + 3 * sigma));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            double dx = x - cx, dy = y - cy;
            double g = height_m * std::exp(-(dx*dx + dy*dy) / (2.0 * sigma * sigma));
            data[y * w + x] += (float)g;
        }
    }
}

int main(int argc, char* argv[]) {
    int w = 200, h = 200;
    const char* outPath = "dsm.tif";
    if (argc >= 2) outPath = argv[1];
    if (argc >= 4) { w = std::atoi(argv[2]); h = std::atoi(argv[3]); }

    std::printf("Generating test DSM: %dx%d -> %s (EPSG:4326)\n", w, h, outPath);

    std::vector<float> data(w * h, 0.0f);
    std::mt19937 rng(42);
    std::normal_distribution<float> noise(0.0f, 0.3f);
    for (int i = 0; i < w * h; ++i) data[i] = noise(rng);

    struct { double cx, cy, h, s; } spikes[] = {
        { 30,  30,  50.0, 1.5}, { 80,  45,  80.0, 1.0},
        {150,  60,  65.0, 2.0}, { 45, 120,  45.0, 1.5},
        {120, 130, 100.0, 1.0}, {170, 150,  70.0, 1.5},
        { 90,  90,  25.0, 1.0}, {160, 180,  30.0, 1.5},
    };

    for (auto& sp : spikes) {
        placeSpike(data, w, h, sp.cx, sp.cy, sp.h, sp.s);
        std::printf("  Spike: (%.0f, %.0f) height=%.0fm sigma=%.1f\n", sp.cx, sp.cy, sp.h, sp.s);
    }

    TIFF* tif = TIFFOpen(outPath, "w");
    if (!tif) { std::fprintf(stderr, "Cannot create: %s\n", outPath); return 1; }

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, w);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, h);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 1);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 32);
    TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, 3); // SAMPLEFORMAT_IEEEFP
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_NONE);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, 1);

    // EPSG:4326 geotransform: 通过 TIFFTAG_IMAGEDESCRIPTION ASCII 存储
    // 格式: "geo:X_origin,pixel_width,0,Y_origin,0,pixel_height"
    char geoStr[256];
    snprintf(geoStr, sizeof(geoStr), "geo:%.10f,%.10f,%.10f,%.10f,%.10f,%.10f",
        116.0, 0.00001, 0.0, 39.0, 0.0, -0.00001);
    TIFFSetField(tif, TIFFTAG_IMAGEDESCRIPTION, geoStr);

    char nodataStr[] = "-9999";
    TIFFSetField(tif, TIFFTAG_GDAL_NODATA, nodataStr);

    for (int row = 0; row < h; ++row)
        TIFFWriteScanline(tif, (void*)(data.data() + row * w), row, 0);

    TIFFClose(tif);

    // 写 .tfw 世界文件（让外部 GIS 软件能正确定位 DSM）
    // 格式: pixel_w, rot_x, rot_y, pixel_h, center_x, center_y
    std::string tfwPath = std::string(outPath);
    size_t dotPos = tfwPath.rfind('.');
    if (dotPos != std::string::npos)
        tfwPath = tfwPath.substr(0, dotPos) + ".tfw";
    else
        tfwPath += ".tfw";

    FILE* tfw = std::fopen(tfwPath.c_str(), "w");
    if (tfw) {
        double pixelW = 0.00001, pixelH = -0.00001;
        double centerX = 116.0 + pixelW / 2.0;   // 左上角像素中心 X
        double centerY = 39.0 + pixelH / 2.0;    // 左上角像素中心 Y
        std::fprintf(tfw, "%.10f\n0\n0\n%.10f\n%.10f\n%.10f\n",
            pixelW, pixelH, centerX, centerY);
        std::fclose(tfw);
        std::printf("World file generated: %s\n", tfwPath.c_str());
    }

    std::printf("DSM generated: %s\n", outPath);
    return 0;
}

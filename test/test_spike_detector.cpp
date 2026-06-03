#include "spike_detector.hpp"
#include <cassert>
#include <cstdio>

void test_raster_view_bounds() {
    float data[6] = {1, 2, 3, 4, 5, 6};
    RasterView rv{data, 3, 2, -9999.0f, true};
    assert(rv.inBounds(0, 0));
    assert(rv.inBounds(1, 2));
    assert(!rv.inBounds(-1, 0));
    assert(!rv.inBounds(2, 0));
    assert(rv.at(0, 0) == 1.0f);
    assert(rv.at(1, 2) == 6.0f);
}

void test_raster_view_nodata() {
    float data[4] = {1, -9999.0f, 3, 4};
    RasterView rv{data, 2, 2, -9999.0f, true};
    assert(rv.isValid(0, 0));
    assert(!rv.isValid(0, 1));
    assert(rv.isValid(1, 0));
}

void test_raster_view_no_nodata() {
    float data[4] = {1, -9999.0f, 3, 4};
    RasterView rv{data, 2, 2, 0.0f, false};
    assert(rv.isValid(0, 1));
}

void test_extract_window_basic() {
    float data[49]; // 7x7
    for (int i = 0; i < 49; i++) data[i] = 0.0f;
    RasterView rv{data, 7, 7, -9999.0f, true};
    CircleWindow w = extractWindow(rv, 3, 3, 1, 2);
    assert(w.inner_values.size() == 5);
    assert(w.outer_values.size() > 0);
}

void test_extract_window_nodata() {
    float data[25]; // 5x5
    for (int i = 0; i < 25; i++) data[i] = 0.0f;
    data[2 * 5 + 2] = -9999.0f;
    RasterView rv{data, 5, 5, -9999.0f, true};
    CircleWindow w = extractWindow(rv, 2, 2, 1, 1);
    assert(w.inner_total == 4); // NoData中心跳过，不计入total
    assert(w.inner_values.size() == 4);
}

void test_vec_max_min() {
    std::vector<float> v = {1, 5, 3, 9, 2};
    assert(vecMax(v) == 9.0f);
    assert(vecMin(v) == 1.0f);
    std::vector<float> empty;
    assert(vecMin(empty) == std::numeric_limits<float>::max());
}

void test_detect_spikes_basic() {
    float data[2500]; // 50x50
    for (int i = 0; i < 2500; i++) data[i] = 0.0f;
    data[25 * 50 + 25] = 100.0f;
    data[25 * 50 + 26] = 90.0f;
    RasterView rv{data, 50, 50, -9999.0f, true};
    double geo[6] = {116.0, 0.00001, 0.0, 39.0, 0.0, -0.00001};

    auto pts = detectSpikes(rv, 2, 3, 40.0f, 0.5, geo);
    assert(!pts.empty());
    bool found = false;
    for (auto& p : pts) {
        if (p.row == 25 && p.col == 25) {
            found = true;
            assert(p.height > 40.0);
            assert(p.altitude >= 0.0);
            assert(p.poly_x.size() == 17);
            break;
        }
    }
    assert(found);
}

void test_detect_spikes_no_spike() {
    float data[400]; // 20x20
    for (int i = 0; i < 400; i++) data[i] = 0.0f;
    RasterView rv{data, 20, 20, -9999.0f, true};
    double geo[6] = {116.0, 0.00001, 0.0, 39.0, 0.0, -0.00001};
    auto pts = detectSpikes(rv, 2, 3, 40.0f, 0.5, geo);
    assert(pts.empty());
}

void test_detect_spikes_edge_skip() {
    float data[400];
    for (int i = 0; i < 400; i++) data[i] = 0.0f;
    data[2 * 20 + 2] = 200.0f;
    RasterView rv{data, 20, 20, -9999.0f, true};
    double geo[6] = {116.0, 0.00001, 0.0, 39.0, 0.0, -0.00001};
    auto pts = detectSpikes(rv, 2, 3, 40.0f, 0.5, geo);
    for (auto& p : pts) assert(!(p.row == 2 && p.col == 2));
}

void test_merge_adjacent_basic() {
    std::vector<DetectedPoint> pts(2);
    pts[0].row = 10; pts[0].col = 10; pts[0].altitude = 5; pts[0].height = 50;
    pts[1].row = 30; pts[1].col = 30; pts[1].altitude = 8; pts[1].height = 45;
    for (int i = 0; i < 2; i++) {
        pts[i].poly_x = {0.0 + i, 0.001 + i, 0.0005 + i, 0.0 + i};
        pts[i].poly_y = {0.0, 0.0, 0.001, 0.0};
    }
    auto merged = mergeAdjacent(pts);
    assert(merged.size() == 2);
}

void test_merge_adjacent_combine() {
    std::vector<DetectedPoint> pts(2);
    pts[0].row = 10; pts[0].col = 10; pts[0].altitude = 5; pts[0].height = 50;
    pts[1].row = 10; pts[1].col = 11; pts[1].altitude = 3; pts[1].height = 42;
    for (int i = 0; i < 2; i++) {
        pts[i].poly_x = {0.0 + i*0.1, 0.01 + i*0.1, 0.005 + i*0.1, 0.0 + i*0.1};
        pts[i].poly_y = {0.0, 0.0, 0.01, 0.0};
    }
    auto merged = mergeAdjacent(pts);
    assert(merged.size() == 1);
    assert(merged[0].altitude == 3.0);
    assert(merged[0].height == 50.0);
    assert(merged[0].poly_x.size() > 3);
}

void test_find_components_empty() {
    std::vector<DetectedPoint> empty;
    auto comps = findConnectedComponents(empty);
    assert(comps.empty());
}

void test_csv_write() {
    std::vector<SpikeResult> spikes(1);
    spikes[0].altitude = 10.1234567890;
    spikes[0].height = 50.9876543210;
    bool ok = writeCsv("test_out.csv", spikes);
    assert(ok);
    FILE* f = std::fopen("test_out.csv", "r"); assert(f);
    char line[256];
    std::fgets(line, sizeof(line), f);
    std::fgets(line, sizeof(line), f);
    std::fclose(f);
    std::remove("test_out.csv");
}

void test_shapefile_write() {
    std::vector<SpikeResult> spikes(1);
    spikes[0].altitude = 10.0;
    spikes[0].height = 50.0;
    spikes[0].poly_x = {116.0, 116.001, 116.0005, 116.0};
    spikes[0].poly_y = {39.0, 39.0, 39.001, 39.0};
    bool ok = writeShapefile("test_shp", spikes);
    assert(ok);
    FILE* f = std::fopen("test_shp.shp", "rb"); assert(f); std::fclose(f);
    f = std::fopen("test_shp.shx", "rb"); assert(f); std::fclose(f);
    f = std::fopen("test_shp.dbf", "rb"); assert(f); std::fclose(f);
    f = std::fopen("test_shp.prj", "rb"); assert(f); std::fclose(f);
    f = std::fopen("test_shp.cpg", "rb"); assert(f); std::fclose(f);
    std::remove("test_shp.shp"); std::remove("test_shp.shx");
    std::remove("test_shp.dbf"); std::remove("test_shp.prj");
    std::remove("test_shp.cpg");
}

int main() {
    test_raster_view_bounds();
    test_raster_view_nodata();
    test_raster_view_no_nodata();
    test_extract_window_basic();
    test_extract_window_nodata();
    test_vec_max_min();
    test_detect_spikes_basic();
    test_detect_spikes_no_spike();
    test_detect_spikes_edge_skip();
    test_merge_adjacent_basic();
    test_merge_adjacent_combine();
    test_find_components_empty();
    test_csv_write();
    test_shapefile_write();
    std::printf("All tests passed!\n");
    return 0;
}

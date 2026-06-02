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
    assert(w.inner_total == 5);
    assert(w.inner_values.size() == 4);
}

void test_vec_max_min() {
    std::vector<float> v = {1, 5, 3, 9, 2};
    assert(vecMax(v) == 9.0f);
    assert(vecMin(v) == 1.0f);
    std::vector<float> empty;
    assert(vecMin(empty) == std::numeric_limits<float>::max());
}

int main() {
    test_raster_view_bounds();
    test_raster_view_nodata();
    test_raster_view_no_nodata();
    test_extract_window_basic();
    test_extract_window_nodata();
    test_vec_max_min();
    std::printf("All tests passed!\n");
    return 0;
}

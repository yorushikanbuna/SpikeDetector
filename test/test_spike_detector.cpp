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

int main() {
    test_raster_view_bounds();
    test_raster_view_nodata();
    test_raster_view_no_nodata();
    std::printf("All RasterView tests passed!\n");
    return 0;
}

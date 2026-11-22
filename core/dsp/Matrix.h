#pragma once
// Row-major 2-D array of doubles (frames x bins / frames x tracks).
#include <vector>
#include <cstddef>

namespace sms {

struct Matrix
{
    int rows = 0, cols = 0;
    std::vector<double> data;

    Matrix() = default;
    Matrix (int r, int c, double v = 0.0) : rows (r), cols (c), data ((size_t) r * (size_t) c, v) {}

    double*       row (int r)       { return data.data() + (size_t) r * (size_t) cols; }
    const double* row (int r) const { return data.data() + (size_t) r * (size_t) cols; }
    double&       at (int r, int c)       { return data[(size_t) r * (size_t) cols + (size_t) c]; }
    double        at (int r, int c) const { return data[(size_t) r * (size_t) cols + (size_t) c]; }
    bool empty() const { return rows == 0; }
};

} // namespace sms

#pragma once
// Reader for the golden files written by tools/gen_golden.py.
#include "dsp/Matrix.h"
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace golden {

struct Array { std::vector<int64_t> shape; std::vector<double> data; bool ok = false; };

inline std::string dir() { return GOLDEN_DIR; }

inline Array load (const std::string& caseName, const std::string& name)
{
    Array a;
    std::ifstream f (dir() + "/" + caseName + "/" + name + ".bin", std::ios::binary);
    if (! f) return a;
    char magic[4];
    f.read (magic, 4);
    if (std::string (magic, 4) != "GLD1") return a;
    int32_t nd = 0;
    f.read ((char*) &nd, 4);
    a.shape.resize ((size_t) nd);
    f.read ((char*) a.shape.data(), 8 * nd);
    size_t n = 1;
    for (auto s : a.shape) n *= (size_t) s;
    a.data.resize (n);
    f.read ((char*) a.data.data(), (std::streamsize) (8 * n));
    a.ok = (bool) f;
    return a;
}

inline sms::Matrix toMatrix (const Array& a)
{
    sms::Matrix m ((int) a.shape[0], a.shape.size() > 1 ? (int) a.shape[1] : 1);
    m.data = a.data;
    return m;
}

inline std::map<std::string, std::string> params (const std::string& caseName)
{
    std::map<std::string, std::string> p;
    std::ifstream f (dir() + "/" + caseName + "/params.txt");
    std::string line;
    while (std::getline (f, line))
    {
        auto eq = line.find ('=');
        if (eq != std::string::npos) p[line.substr (0, eq)] = line.substr (eq + 1);
    }
    return p;
}

} // namespace golden

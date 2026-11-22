#pragma once
// Minimal WAV reader/writer for the CLI tools (PCM 16/24/32, float32; mono or downmixed).
// The plugin uses juce::AudioFormatManager instead.
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace wavio {

struct Audio { std::vector<double> x; double fs = 0; int channels = 0; std::string error; };

inline Audio read (const std::string& path)
{
    Audio a;
    std::ifstream f (path, std::ios::binary);
    if (! f) { a.error = "cannot open " + path; return a; }
    std::vector<char> d ((std::istreambuf_iterator<char> (f)), {});
    if (d.size() < 12 || std::memcmp (d.data(), "RIFF", 4) || std::memcmp (d.data() + 8, "WAVE", 4)) { a.error = "not a WAV file"; return a; }
    uint16_t fmt = 0, ch = 0, bits = 0; uint32_t sr = 0;
    size_t pos = 12; const char* data = nullptr; uint32_t dataLen = 0;
    while (pos + 8 <= d.size())
    {
        uint32_t len; std::memcpy (&len, d.data() + pos + 4, 4);
        if (! std::memcmp (d.data() + pos, "fmt ", 4))
        {
            std::memcpy (&fmt, d.data() + pos + 8, 2); std::memcpy (&ch, d.data() + pos + 10, 2);
            std::memcpy (&sr, d.data() + pos + 12, 4); std::memcpy (&bits, d.data() + pos + 22, 2);
            if (fmt == 0xFFFE && len >= 26) std::memcpy (&fmt, d.data() + pos + 32, 2);
        }
        else if (! std::memcmp (d.data() + pos, "data", 4))
        {
            data = d.data() + pos + 8; dataLen = (uint32_t) std::min<size_t> (len, d.size() - pos - 8);
        }
        pos += 8 + len + (len & 1);
    }
    if (! data || ch == 0) { a.error = "missing fmt/data chunk"; return a; }
    const int bps = bits / 8;
    const size_t n = dataLen / (size_t) (bps * ch);
    a.fs = sr; a.channels = ch; a.x.assign (n, 0.0);
    for (size_t i = 0; i < n; ++i)
    {
        double sum = 0;
        for (int c = 0; c < ch; ++c)
        {
            const char* p = data + (i * (size_t) ch + (size_t) c) * (size_t) bps;
            double v = 0;
            if (fmt == 3 && bits == 32) { float fv; std::memcpy (&fv, p, 4); v = fv; }
            else if (bits == 16) { int16_t s; std::memcpy (&s, p, 2); v = (double) (float) (s / 32768.0f); }
            else if (bits == 24) { int32_t s = (int32_t) ((uint32_t) (uint8_t) p[0] << 8 | (uint32_t) (uint8_t) p[1] << 16 | (uint32_t) (uint8_t) p[2] << 24) >> 8; v = s / 8388608.0; }
            else if (bits == 32) { int32_t s; std::memcpy (&s, p, 4); v = s / 2147483648.0; }
            else { a.error = "unsupported sample format"; return a; }
            sum += v;
        }
        a.x[i] = sum / ch;
    }
    return a;
}

inline bool write16 (const std::string& path, const std::vector<float>& y, double fs)
{
    std::ofstream f (path, std::ios::binary);
    if (! f) return false;
    const uint32_t n = (uint32_t) y.size(), dataLen = n * 2, sr = (uint32_t) fs, br = sr * 2;
    const uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
    const uint32_t riffLen = 36 + dataLen, fmtLen = 16;
    f.write ("RIFF", 4); f.write ((const char*) &riffLen, 4); f.write ("WAVE", 4);
    f.write ("fmt ", 4); f.write ((const char*) &fmtLen, 4); f.write ((const char*) &pcm, 2); f.write ((const char*) &ch, 2);
    f.write ((const char*) &sr, 4); f.write ((const char*) &br, 4); f.write ((const char*) &ba, 2); f.write ((const char*) &bits, 2);
    f.write ("data", 4); f.write ((const char*) &dataLen, 4);
    for (float v : y)
    {
        // sms-tools wavwrite: int16(y * 2**15) (truncation, with clipping guard)
        double s = (double) v * 32768.0;
        s = s > 32767 ? 32767 : (s < -32768 ? -32768 : s);
        int16_t q = (int16_t) s;
        f.write ((const char*) &q, 2);
    }
    return (bool) f;
}

} // namespace wavio

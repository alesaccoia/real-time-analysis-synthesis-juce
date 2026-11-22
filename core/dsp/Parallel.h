#pragma once
// Minimal chunked parallel-for (SPEC section 7: per-frame-chunk parallelism for the DFT/peak and
// synthesis stages; tracking stays sequential). Chunks are contiguous and processed in a fixed
// layout, so results are deterministic for a given thread count.
#include <algorithm>
#include <thread>
#include <vector>

namespace sms::dsp {

inline int numWorkers()
{
    static const int n = std::max (1, std::min (8, (int) std::thread::hardware_concurrency()));
    return n;
}

// Calls fn(chunkIndex, begin, end) for nChunks contiguous ranges covering [0, n).
// Returns the number of chunks used.
template <typename F>
int parallelChunks (int n, int minPerChunk, F&& fn)
{
    const int chunks = std::max (1, std::min (numWorkers(), n / std::max (1, minPerChunk)));
    if (chunks == 1) { fn (0, 0, n); return 1; }
    std::vector<std::thread> threads;
    threads.reserve ((size_t) chunks - 1);
    auto range = [&] (int c, int& b, int& e) { b = (int) ((long long) n * c / chunks); e = (int) ((long long) n * (c + 1) / chunks); };
    for (int c = 1; c < chunks; ++c)
    {
        int b, e;
        range (c, b, e);
        threads.emplace_back ([&fn, c, b, e] { fn (c, b, e); });
    }
    int b, e;
    range (0, b, e);
    fn (0, b, e);
    for (auto& t : threads) t.join();
    return chunks;
}

} // namespace sms::dsp

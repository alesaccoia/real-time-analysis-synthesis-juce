// Benchmark: every model on a 5 s version of its default sound (Release build).
//   bench <sounds-dir> [repeats]
// Prints a Markdown table: cold render (empty cache) and warm re-renders after a single
// parameter change (shows the stage cache at work).
#include "models/IModel.h"
#include "WavIO.h"
#include <algorithm>
#include <cstdio>
#include <map>

static double median (std::vector<double> v)
{
    std::sort (v.begin(), v.end());
    return v.empty() ? 0 : v[v.size() / 2];
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "resources/sounds";
    const int reps = argc > 2 ? std::max (1, std::atoi (argv[2])) : 5;
    // (model, warm-change parameter, new value)
    struct Case { const char* id; const char* param; double value; };
    const Case cases[] = { { "stft", "H", 256 }, { "sine", "t", -70 }, { "harmonic", "f0et", 5 }, { "stochastic", "stocf", 0.2 },
                           { "spr", "t", -70 }, { "sps", "stocf", 0.3 }, { "hpr", "t", -90 }, { "hps", "minSineDur", 0.05 } };
    std::printf ("| model | sound (5 s) | cold render ms | warm (%s change) ms | frames | slowest stages (cold) |\n|---|---|---|---|---|---|\n", "1 param");
    for (auto& c : cases)
    {
        auto m = sms::createModel (c.id);
        auto a = wavio::read (dir + "/" + m->defaultSound());
        if (! a.error.empty()) { std::fprintf (stderr, "%s\n", a.error.c_str()); return 1; }
        // loop the file to exactly 5 s
        std::vector<double> x ((size_t) (5.0 * a.fs));
        for (size_t i = 0; i < x.size(); ++i) x[i] = a.x[i % a.x.size()];
        sms::ModelInput in { std::make_shared<std::vector<double>> (x), a.fs, 1 };
        auto v = m->schema().defaults();
        sms::ConstraintSolver::solve (m->schema(), v, { a.fs, (int) x.size() });
        std::vector<double> cold, warm;
        std::map<std::string, double> stageSum;
        int frames = 0;
        for (int r = 0; r < reps; ++r)
        {
            sms::StageCache cache;
            sms::CancelToken cancel;
            auto res = m->render (in, v, cache, cancel);
            cold.push_back (res->stats.totalMs);
            for (auto& [n, ms] : res->stats.stageMs) stageSum[n] += ms / reps;
            frames = res->stats.frames;
            auto v2 = v;
            v2[c.param] = c.value;
            sms::ConstraintSolver::solve (m->schema(), v2, { a.fs, (int) x.size() }, c.param);
            warm.push_back (m->render (in, v2, cache, cancel)->stats.totalMs);
        }
        std::vector<std::pair<double, std::string>> st;
        for (auto& [n, ms] : stageSum) st.push_back ({ ms, n });
        std::sort (st.rbegin(), st.rend());
        std::string top;
        for (size_t i = 0; i < std::min<size_t> (3, st.size()); ++i)
        {
            char b[64];
            std::snprintf (b, sizeof b, "%s%s %.1f", i ? ", " : "", st[i].second.c_str(), st[i].first);
            top += b;
        }
        std::printf ("| %s | %s | %.1f | %.1f (%s) | %d | %s |\n", c.id, m->defaultSound().c_str(), median (cold), median (warm), c.param, frames, top.c_str());
    }
    return 0;
}

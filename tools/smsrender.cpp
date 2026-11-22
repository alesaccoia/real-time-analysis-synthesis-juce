// smsrender: render a model offline from the command line.
//   smsrender --model spr --in file.wav --out dir/ [--param t=-80 ...] [--repeat n]
// Writes <out>/<component>.wav, <out>/tracks.csv and prints stage timings.
#include "models/IModel.h"
#include "WavIO.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

int main (int argc, char** argv)
{
    std::string model = "sine", inPath, outDir = ".";
    std::vector<std::pair<std::string, std::string>> overrides;
    int repeat = 1;
    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string (argv[++i]) : std::string(); };
        if (a == "--model") model = next();
        else if (a == "--in") inPath = next();
        else if (a == "--out") outDir = next();
        else if (a == "--repeat") repeat = std::max (1, std::stoi (next()));
        else if (a == "--param")
        {
            auto kv = next();
            auto eq = kv.find ('=');
            if (eq != std::string::npos) overrides.push_back ({ kv.substr (0, eq), kv.substr (eq + 1) });
        }
        else { std::cerr << "unknown argument " << a << "\n"; return 2; }
    }
    auto m = sms::createModel (model);
    if (! m) { std::cerr << "unknown or unimplemented model: " << model << "\n"; return 2; }
    if (inPath.empty()) { std::cerr << "usage: smsrender --model <id> --in <file.wav> --out <dir> [--param k=v]\n"; return 2; }
    auto audio = wavio::read (inPath);
    if (! audio.error.empty()) { std::cerr << audio.error << "\n"; return 1; }

    const auto& schema = m->schema();
    auto values = schema.defaults();
    for (auto& [k, v] : overrides)
    {
        auto* s = schema.find (k);
        if (! s) { std::cerr << "unknown parameter " << k << "\n"; return 2; }
        if (s->type == sms::ParamType::Choice)
        {
            auto it = std::find (s->choices.begin(), s->choices.end(), v);
            if (it == s->choices.end()) { std::cerr << "bad choice " << v << "\n"; return 2; }
            values[k] = (double) (it - s->choices.begin());
        }
        else values[k] = std::stod (v);
    }
    sms::ConstraintContext ctx { audio.fs, (int) audio.x.size() };
    auto before = values;
    sms::ConstraintSolver::solve (schema, values, ctx);
    for (auto& [k, v] : values)
        if (before[k] != v) std::cerr << "note: " << k << " adjusted " << before[k] << " -> " << v << "\n";

    sms::ModelInput in { std::make_shared<std::vector<double>> (audio.x), audio.fs, 1 };
    sms::StageCache cache;
    sms::CancelToken cancel;
    std::shared_ptr<const sms::RenderResult> r;
    try
    {
        for (int k = 0; k < repeat; ++k)
        {
            if (k > 0) cache.clear();
            r = m->render (in, values, cache, cancel);
            std::printf ("render %d: %.2f ms (", k, r->stats.totalMs);
            for (auto& [n, ms] : r->stats.stageMs) std::printf (" %s=%.2f", n.c_str(), ms);
            std::printf (" ) frames=%d maxTracks=%d\n", r->stats.frames, r->stats.maxActiveTracks);
        }
    }
    catch (const std::exception& e) { std::cerr << "render error: " << e.what() << "\n"; return 1; }

    std::filesystem::create_directories (outDir);
    for (auto& [c, buf] : r->components)
        wavio::write16 (outDir + "/" + sms::componentName (c) + ".wav", *buf, r->fs);
    if (r->trackFreq)
    {
        std::ofstream csv (outDir + "/tracks.csv");
        for (int f = 0; f < r->trackFreq->rows; ++f)
        {
            for (int k = 0; k < r->trackFreq->cols; ++k) csv << (k ? "," : "") << r->trackFreq->at (f, k);
            csv << "\n";
        }
    }
    for (auto& w : r->warnings) std::cerr << "warning: " << w.message << "\n";
    return 0;
}

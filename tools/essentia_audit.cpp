// Lists the algorithms available in the linked (lightweight) Essentia build and
// checks the ones SPEC section 3 needs. Output: Markdown on stdout.
// (Moved here from the old PluginProcessor smoke test.)
#include <essentia/essentia.h>
#include <essentia/algorithmfactory.h>
#include <algorithm>
#include <iostream>
#include <memory>

int main()
{
    essentia::init();
    auto keys = essentia::standard::AlgorithmFactory::keys();
    std::sort (keys.begin(), keys.end());
    const char* needed[] = { "SineModelAnal", "SineModelSynth", "SprModelAnal", "SprModelSynth",
                             "SpsModelAnal", "SpsModelSynth", "HarmonicModelAnal", "HprModelAnal",
                             "HpsModelAnal", "SineSubtraction", "StochasticModelAnal",
                             "StochasticModelSynth", "SpectralPeaks", "HarmonicPeaks", "PitchYinFFT",
                             "Spectrum", "FFT", "IFFT", "Windowing" };
    std::cout << "# Essentia audit\n\nEssentia version: " << essentia::version << "\n\n";
    std::cout << "## Algorithms needed by SPEC section 3\n\n| Algorithm | Present | Creates |\n|---|---|---|\n";
    for (auto n : needed)
    {
        const bool present = std::find (keys.begin(), keys.end(), n) != keys.end();
        bool creates = false;
        if (present)
        {
            try
            {
                std::unique_ptr<essentia::standard::Algorithm> a (essentia::standard::AlgorithmFactory::create (n));
                creates = a != nullptr;
            }
            catch (const std::exception& e) { creates = false; }
        }
        std::cout << "| " << n << " | " << (present ? "yes" : "**no**") << " | " << (creates ? "yes" : (present ? "**no**" : "-")) << " |\n";
    }
    std::cout << "\n## All registered algorithms (" << keys.size() << ")\n\n";
    for (auto& k : keys) std::cout << "- " << k << "\n";
    essentia::shutdown();
    return 0;
}

# Dependencies (not committed; see .gitignore)

| Library | Location | Version / commit |
|---|---|---|
| JUCE | `libs/JUCE` | 9.0.6 — `654bdbc7a9db0dae90849b44abe91f339e9f0768` |
| Essentia | `libs/essentia` (static "lightweight" build in `libs/essentia/install`) | 2.1-beta6-dev — `df27f949d7827a43b4afc216fd5c788454b0f8a4` |
| sms-tools (reference, Python) | `sms-tools-materials/.venv` (pip `sms-tools==1.2`) and `third_party/sms-tools` (git clone --depth 1, for the C sources) | 1.2 |
| Catch2 | FetchContent | v3.7.1 |
| Eigen3 | pkg-config (Homebrew) | system |

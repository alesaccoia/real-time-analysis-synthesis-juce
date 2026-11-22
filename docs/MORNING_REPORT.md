# Sabah Raporu — RTAnalSynth (SMS Spectral Lab)

Günaydın! Gece boyunca SPEC'teki **tüm fazlar (0–7) tamamlandı**, her faz build + test + commit ile
kapatıldı. Hiçbir test atlanmadı, sahte "geçti" yok. Ayrıntılı ilerleme: `docs/PROGRESS.md`.

## 1. Ne yapıldı

| Faz | Sonuç |
|---|---|
| 0 | git (`main`), `.gitignore`, `docs/DEPENDENCIES.md` (JUCE 9.0.6 `654bdbc`, Essentia `df27f94`), `build-dev/` (Ninja yok → Xcode), Essentia denetimi (`docs/essentia-audit.md`: gereken tüm algoritmalar var), smoke test işlemciden CLI'ya taşındı |
| 1 | `core/` (JUCE'suz C++17): pencereler, FFT (pocketfft = scipy'nin FFT'si), dftAnal/Synth, STFT, peak detection/interp, **genSpecSines'ın C sürümü** (tablo + float aritmetiği birebir), sineTracking, cleaning, sineModelAnal/Synth, sineSubtraction, SPR. `tools/gen_golden.py`, `smsrender` CLI |
| 2 — **Milestone A** | Standalone açılıyor, **bendir.wav otomatik yükleniyor**, Sine/SPR/STFT render edilip döngüde çalıyor; parametre değişince eşik + 120 ms pencere + latest-wins/iptal ile yeniden render, görüntü ve ses güncelleniyor (30 ms crossfade, ses atlamıyor) |
| 3 | Harmonic (TWM_C portu, f0Twm, harmonicDetection), Stochastic (scipy `resample` + `splrep/splev` = not-a-knot spline), SPS, HPR, HPS. **8 sekmenin hepsi aktif** |
| 4 | Sweep animasyonu (yumuşak kenarlı, yeni sonuç gelince imleçten yeniden başlar, kapatılabilir), "input − output" fark dinleme, sabit dB aralığı, colormap, arka plan seçimi, model başına sms-tools frekans aralığı (5/10/15 kHz), ses thread'i için tahsis-koruma testi |
| 5 | MIDI Learn: herhangi bir kontrole sağ tık → öğren (mutlak / göreli 64±n / göreli ikiye tümleyen), "MIDI" menüsünde MiniLab profili (knob 1–8 → aktif modelin en önemli 8 parametresi, fader'lar → mix; CC numaraları Learn ile alınıyor). Eşlemeler + parametreler + mix plugin state'ine kaydediliyor |
| 6 | `bench` aracı + `docs/PERFORMANCE.md`: **SPR 5 s soğuk render 152 ms → 30 ms** (hedef < 100 ms). Tüm modeller < 35 ms |
| 7 | Essentia arka ucu (Sine/SPR/SPS) — arayüzden "Essentia" seçilebiliyor, aynı parametre değerleriyle anında karşılaştırma. `docs/learning-guide.md` (her C++ fonksiyonu → Python karşılığı, formül, neden) |

## 2. Nasıl çalıştırılır

Uygulama (Release, hazır derlenmiş):
```bash
open /Users/furkan.ersoz/Educations/DSPforSMC/RTAnalSynth/build-dev/RTAnalSynth_artefacts/Release/Standalone/RTAnalSynth.app
```
Debug sürümü: `.../build-dev/RTAnalSynth_artefacts/Debug/Standalone/RTAnalSynth.app`
VST3 / AU: `.../build-dev/RTAnalSynth_artefacts/Release/VST3/RTAnalSynth.vst3`, `.../Release/AU/RTAnalSynth.component`

Yeniden derleme ve testler (`RTAnalSynth/` içinde):
```bash
cmake -S . -B build-dev -G Xcode
```
```bash
cmake --build build-dev --config Debug
```
```bash
cd build-dev && ctest -C Debug --output-on-failure
```
Kullanım ipuçları: dosyayı pencereye sürükle-bırak; "Load example" modelin sms-tools varsayılan sesini
yükler; çift tık = varsayılan değer; spektrograma tıklamak oynatma konumunu değiştirir; MIDI giriş
cihazı Standalone'da **Options → Audio/MIDI Settings**'ten seçilir.

## 3. Test sonuçları (hepsi geçiyor — 7/7 CTest)

| Test | İçerik | Sonuç |
|---|---|---|
| `gen_golden` | Python sms-tools 1.2'den 21 golden vaka üretir (`build-dev/golden`, ~170 MB, commit edilmez) | ✅ |
| `smscore_tests` | 30 test vakası, 1061 assertion: pencereler (<1e-14), STFT mX/pX (<1e-4), peak freq (<0.01 Hz) / mag (<0.01 dB), izler (kare başına aktif iz sayısı **birebir aynı**, freq < 0.05 Hz), f0 (≥ %99 kare aynı), sines/residual SNR > 60 dB, stokastik zarf RMS < 0.5 dB + numpy rastgele sayıları tekrar oynatılarak örnek bazlı SNR > 60 dB, 12 kısıt kuralı + sms-tools hata senaryoları, stage cache, iptal, MIDI, paralel render determinizmi | ✅ |
| `rt_tests` | Ses thread'inde **sıfır bellek tahsisi** (2000 blok, 20 sonuç değişimi), tıklamasız geçiş, mute/solo/A-B/dry-wet/fark modu | ✅ |
| `essentia_tests` | Essentia Sine/SPR/SPS: bizim sines ile korelasyon **0.997, gecikme 0** | ✅ |
| `standalone_smoke` | Uygulama 5 s açık kalıyor, çökmüyor | ✅ |
| `standalone_selftest` | Gerçek uygulamada asenkron uçtan uca: açılışta Sine+bendir, t değişimi → yeniden render, ani değişiklik serisi → yalnızca son değer, SPR residual, "N follows M" (4001 → 4096), STFT+piano, MIDI CC ile H değişimi, state kaydet/geri yükle, Essentia SPR | ✅ |
| `ui_snapshot` | Her model için ekran görüntüsü üretir | ✅ |

## 4. Ekran görüntüleri

`docs/screenshots/` — `model_stft.png`, `model_sine.png`, `model_harmonic.png`, `model_stochastic.png`,
`model_spr.png`, `model_sps.png`, `model_hpr.png`, `model_hps.png`, `model_spr_essentia.png`.
Hepsini kendim kontrol ettim (boş spektrogram, taşan etiket, yanlış eksen yok).

## 5. Açık kararlar (özet — tamamı `docs/DECISIONS.md`)

- **Golden veri commit edilmiyor** (~170 MB); CTest `gen_golden` ile venv'den üretiliyor.
- **genSpecSines ve TWM'nin C sürümleri** portlandı (sms-tools referansı derlenmiş C'yi kullanıyor).
- **M tek sayı kuralı** yalnızca sinüzoidal/harmonik modellerde; STFT'nin sms-tools varsayılanı M=1024 çift olduğu için STFT'de serbest.
- Kural 2 "**N, M'yi takip eder**" olarak uygulandı.
- sms-tools'un vermediği sert aralıklar seçildi (t ∈ [−150, 0], maxnSines ∈ [1, 500], nH ∈ [1, 500] …).
- Model parametreleri **host-otomasyonlu değil** (iç ParamValues + state); MIDI Learn donanım kontrolünü karşılıyor.
- Sonuç geçişi SPEC gereği **equal-power** crossfade: neredeyse aynı sonuçlarda 30 ms boyunca +3 dB'lik kısa tümsek (test ölçtü, tık yok).
- Bilinçli sapmalar `docs/deviations.md`'de: SPS/HPS'de gerçek fs, sabit tohumlu gürültü, **sms-tools'un N > 4H'de çöktüğü stochasticModelSynth hatası düzeltildi**, SPS/HPS arka planı doğru frekans ekseninde.
- Essentia: kendi bileşik algoritmaları kullanıldı; pencere sabit (blackmanharris92), çerçeve = N, t sabit −74 dB (Essentia'nın SprModelAnal'ı t'yi iletmiyor) — durum çubuğunda yazıyor. Essentia Harmonic (PitchYinFFT) ertelendi.
- 30 s'den uzun dosyalar kırpılıyor; döngü dikişinde fade yok.
- `--selftest`/`--snapshot` sonunda uygulama varsayılana dönüyor (Standalone kapanışta state'i kaydettiği için sabah Sine + bendir.wav ile açılır).

## 6. Senin gözünle bakılması gerekenler

1. **Kulakla dinleme** — en önemlisi. Parametreleri çevirirken geçişin (30 ms equal-power) ve sweep'in hoşuna gidip gitmediği; özellikle neredeyse aynı sonuçlarda +3 dB tümsek duyuluyor mu? Gerekirse equal-gain'e geçmek tek satır.
2. **AU doğrulaması**: `auval` çalıştırmadım, çünkü AU'yu `~/Library/Audio/Plug-Ins/Components`'e kopyalamak RTAnalSynth dışına yazmak demek (kural). İstersen:
   ```bash
   cp -R /Users/furkan.ersoz/Educations/DSPforSMC/RTAnalSynth/build-dev/RTAnalSynth_artefacts/Release/AU/RTAnalSynth.component ~/Library/Audio/Plug-Ins/Components/
   ```
   ```bash
   auval -v aumu Rtas Dsms
   ```
   VST3/AU'yu bir DAW'da da açıp denemek gerekiyor (derleniyorlar, DAW'da test edilmedi).
3. **MiniLab 3**: gerçek cihazla test edilmedi (mantık birim testli). Knob'lar göreli modda gönderiyorsa "relative 64±n" ya da "two's complement" seçeneklerinden hangisinin doğru olduğunu sağ tık menüsünden dene.
4. **Harmonik varsayılanlarda sarı uyarı**: sms-tools'un kendi varsayılanları (ör. Harmonic M=1201, minf0=130) SPEC kural 4'ün yumuşak sınırını ihlal ediyor (M < 6·fs/minf0 = 2036) → panelde sarı görünüyor. Bu bilinçli (bilgi amaçlı); rahatsız ederse kapatılabilir.
5. Essentia modunda pencere/M/t kontrolleri hâlâ görünüyor ama etkisiz (durum çubuğunda yazıyor); istersen bu modda soluklaştırılabilir.
6. SPEC'te opsiyonel olup yapılmayanlar: DFT "slice view" (Faz 7 opsiyonel), H'yi açan "Advanced" panel, Essentia Harmonic.

## 7. Commit'ler

```
2b84e27 phase 7: Essentia backend (Sine/SPR/SPS), learning guide, architecture, README
6b64af7 phase 6: benchmark, parallel frame chunks, faster dftAnal; PERFORMANCE.md
b74cca8 phase 5: MIDI Learn (absolute/relative), MiniLab profile, state save/restore
28f2305 phase 4: sweep edge, difference listening, RT allocation-guard tests
309b9af phase 3: harmonic, stochastic, SPS, HPR, HPS models with golden tests
f016a07 milestone A: standalone app with Sine/SPR/STFT, render scheduler, loop player, UI, self-tests
2c7ae62 phase 1: core STFT/Sine/SPR port, golden tests, smsrender, params + models
39321d5 phase 0: setup, essentia audit, golden generator, core skeleton
35df6ed phase 0: baseline
```
Remote'a push edilmedi (remote tanımlı değil).

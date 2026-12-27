#include "dsp/VttCompEngine.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace vtt::tests
{

namespace
{
double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
double linToDb(double lin) { return 20.0 * std::log10(std::max(std::abs(lin), 1e-12)); }
} // namespace

int runCleanWrapperTests(const std::filesystem::path& outputDir)
{
    std::filesystem::create_directories(outputDir);
    int failures = 0;

    auto check = [&](const std::string& name, bool ok, const std::string& detail) {
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << " -- " << detail << "\n";
        if (!ok)
            ++failures;
    };

    // 1. Mix 0% with neutral trims -> exact dry signal (even with heavy threshold/ratio/makeup)
    {
        vtt::dsp::VttCompEngine eng;
        eng.prepare(48000.0, 512, 2);

        vtt::dsp::EngineParams p;
        p.thresholdDb  = -40.0f;
        p.ratio        = 20.0f;
        p.makeupDb     = 12.0f;
        p.inputTrimDb  = 0.0f;
        p.outputTrimDb = 0.0f;
        p.mixPct       = 0.0f;

        std::vector<float> origL(2048), origR(2048);
        for (int i = 0; i < 2048; ++i)
        {
            origL[i] = 0.6f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f);
            origR[i] = 0.4f * std::cos(2.0f * 3.14159265f * 880.0f * i / 48000.0f);
        }
        auto procL = origL;
        auto procR = origR;
        float* ptrs[2] = {procL.data(), procR.data()};
        eng.process(ptrs, 2, nullptr, 0, false, 2048, p);

        const int lat = eng.getLatencySamples();
        double maxDiff = 0.0;
        for (int i = lat; i < 2048; ++i)
        {
            maxDiff = std::max(maxDiff, std::abs(static_cast<double>(procL[i] - origL[i - lat])));
            maxDiff = std::max(maxDiff, std::abs(static_cast<double>(procR[i] - origR[i - lat])));
        }
        check("CleanWrapper Mix 0% Neutral Trims = Delay-Aligned Dry Unity", maxDiff < 1e-6,
              "latency=" + std::to_string(lat) + ", maxAbsDiff=" + std::to_string(maxDiff));
    }

    // 2. External Sidechain: Pulses compress main signal; Connected Silence NEVER falls back to internal!
    {
        vtt::dsp::VttCompEngine eng;
        eng.prepare(48000.0, 512, 2);

        vtt::dsp::EngineParams p;
        p.thresholdDb = -24.0f;
        p.ratio       = 10.0f;
        p.kneeDb      = 0.0f;
        p.attackMs    = 1.0f;
        p.releaseMs   = 20.0f;
        p.scSource    = vtt::dsp::SidechainSource::External;

        // 2a. External bus connected & SILENT while main signal is loud (-6 dBFS)
        std::vector<float> mainL(4800, static_cast<float>(dbToLin(-6.0)));
        std::vector<float> mainR(4800, static_cast<float>(dbToLin(-6.0)));
        std::vector<float> extSilentL(4800, 0.0f);
        std::vector<float> extSilentR(4800, 0.0f);

        float* mPtrs[2]       = {mainL.data(), mainR.data()};
        const float* scPtrs[2] = {extSilentL.data(), extSilentR.data()};
        vtt::dsp::BlockTelemetry bt{};
        eng.process(mPtrs, 2, scPtrs, 2, true, 4800, p, &bt);

        const double grOnSilentExt = linToDb(dbToLin(-6.0)) - linToDb(mainL.back());
        check("CleanWrapper External SC Connected+Silent (No Fallback to Internal)",
              bt.usingExternal && std::abs(grOnSilentExt) < 1e-4,
              "usingExt=" + std::to_string(bt.usingExternal) + ", grDb=" + std::to_string(grOnSilentExt));

        // 2b. External bus connected with -6 dBFS pulse -> compresses quiet main signal (-20 dBFS)
        eng.reset();
        std::vector<float> quietL(4800, static_cast<float>(dbToLin(-20.0)));
        std::vector<float> quietR(4800, static_cast<float>(dbToLin(-20.0)));
        std::vector<float> extPulseL(4800, static_cast<float>(dbToLin(-6.0)));
        std::vector<float> extPulseR(4800, static_cast<float>(dbToLin(-6.0)));
        float* qPtrs[2]        = {quietL.data(), quietR.data()};
        const float* pScPtrs[2] = {extPulseL.data(), extPulseR.data()};
        eng.process(qPtrs, 2, pScPtrs, 2, true, 4800, p, &bt);

        const double grOnPulseExt = -20.0 - linToDb(quietL.back());
        check("CleanWrapper External SC Pulse Triggers Compression",
              bt.usingExternal && grOnPulseExt > 15.5,
              "grDb=" + std::to_string(grOnPulseExt) + " (expected ~16.2 dB)");
    }

    // 3. Detector HPF/LPF do NOT color main audio directly (test with Ratio 1:1)
    {
        vtt::dsp::VttCompEngine eng;
        eng.prepare(48000.0, 512, 2);

        vtt::dsp::EngineParams p;
        p.ratio       = 1.0f;
        p.scHpfOn     = true;
        p.scHpfFreqHz = 400.0f;
        p.scLpfOn     = true;
        p.scLpfFreqHz = 2000.0f;
        p.scListen    = false;

        std::vector<float> origL(2048), origR(2048);
        for (int i = 0; i < 2048; ++i)
        {
            origL[i] = 0.5f * std::sin(2.0f * 3.14159265f * 60.0f * i / 48000.0f);   // below HPF
            origR[i] = 0.5f * std::sin(2.0f * 3.14159265f * 8000.0f * i / 48000.0f); // above LPF
        }
        auto procL = origL;
        auto procR = origR;
        float* ptrs[2] = {procL.data(), procR.data()};
        eng.process(ptrs, 2, nullptr, 0, false, 2048, p);

        const int lat = eng.getLatencySamples();
        double maxDiff = 0.0;
        for (int i = lat; i < 2048; ++i)
        {
            maxDiff = std::max(maxDiff, std::abs(static_cast<double>(procL[i] - origL[i - lat])));
            maxDiff = std::max(maxDiff, std::abs(static_cast<double>(procR[i] - origR[i - lat])));
        }
        check("CleanWrapper Detector Filters Do Not Color Main Output", maxDiff < 1e-6,
              "latency=" + std::to_string(lat) + ", maxAbsDiff=" + std::to_string(maxDiff));
    }

    // 4. Multi-sample-rate & Mono/Stereo stability with silence, impulses, bursts, extreme automation
    {
        bool allFinite = true;
        for (double sr : {44100.0, 48000.0, 96000.0})
        {
            for (int ch : {1, 2})
            {
                vtt::dsp::VttCompEngine eng;
                eng.prepare(sr, 1024, ch);

                std::vector<float> bufL(4096, 0.0f), bufR(4096, 0.0f);
                bufL[10] = 1.0f; // impulse
                for (int i = 500; i < 1500; ++i)
                {
                    bufL[i] = 0.8f * std::sin(2.0f * 3.14159265f * 1000.0f * i / static_cast<float>(sr));
                    bufR[i] = -0.3f * std::sin(2.0f * 3.14159265f * 1000.0f * i / static_cast<float>(sr));
                }

                const int blockSizes[] = {1, 64, 257, 1024};
                int pos = 0;
                int bIdx = 0;
                while (pos < 4096)
                {
                    const int bs = std::min(blockSizes[bIdx++ % 4], 4096 - pos);
                    vtt::dsp::EngineParams p;
                    p.thresholdDb = (bIdx % 2 == 0) ? -60.0f : 0.0f;
                    p.ratio       = (bIdx % 2 == 0) ? 20.0f : 1.0f;
                    p.kneeDb      = (bIdx % 2 == 0) ? 24.0f : 0.0f;
                    p.attackMs    = (bIdx % 2 == 0) ? 0.1f : 200.0f;
                    p.releaseMs   = (bIdx % 2 == 0) ? 10.0f : 2000.0f;
                    p.mixPct      = (bIdx % 3 == 0) ? 0.0f : 100.0f;
                    p.bypass      = (bIdx % 5 == 0);

                    float* ptrs[2] = {bufL.data() + pos, bufR.data() + pos};
                    eng.process(ptrs, ch, nullptr, 0, false, bs, p);
                    pos += bs;
                }

                for (int i = 0; i < 4096; ++i)
                {
                    if (!std::isfinite(bufL[i]) || (ch > 1 && !std::isfinite(bufR[i])))
                        allFinite = false;
                }
            }
        }
        check("CleanWrapper Mono/Stereo 44.1/48/96kHz Extreme Automation Stability", allFinite,
              allFinite ? "all samples finite" : "non-finite detected");
    }

    // 5. Click-free mode switching (Clean -> FET -> Opto -> Clean) & constant latency
    {
        vtt::dsp::VttCompEngine eng;
        eng.prepare(48000.0, 256, 2);
        const int lat0 = eng.getLatencySamples();

        std::vector<float> l(4096), r(4096);
        for (int i = 0; i < 4096; ++i)
        {
            l[i] = 0.25f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f);
            r[i] = l[i];
        }

        double maxJump = 0.0;
        bool latConst  = true;
        const vtt::dsp::CompressorMode modes[4] = {
            vtt::dsp::CompressorMode::Clean,
            vtt::dsp::CompressorMode::FET,
            vtt::dsp::CompressorMode::Opto,
            vtt::dsp::CompressorMode::Clean
        };

        for (int seg = 0; seg < 4; ++seg)
        {
            vtt::dsp::EngineParams p;
            p.mode    = modes[seg];
            p.colorOn = (seg == 1 || seg == 2);
            float* ptrs[2] = {l.data() + seg * 1024, r.data() + seg * 1024};
            eng.process(ptrs, 2, nullptr, 0, false, 1024, p);
            if (eng.getLatencySamples() != lat0)
                latConst = false;
        }
        for (int i = 32; i < 4096; ++i)
            maxJump = std::max(maxJump, std::abs(static_cast<double>(l[i] - l[i - 1])));

        check("Engine Click-Free Mode/Color Switching & Constant Latency",
              latConst && maxJump < 0.08,
              "latency=" + std::to_string(lat0) + " (const=" + std::to_string(latConst)
                  + "), maxSampleJump=" + std::to_string(maxJump));
    }

    // Re-entering a dormant mode must not restore GR from an earlier phrase.
    {
        double worst = 0;
        bool compressed = true;
        for (auto mode : {dsp::CompressorMode::Clean, dsp::CompressorMode::FET, dsp::CompressorMode::Opto})
        {
            dsp::VttCompEngine e;
            e.prepare(48000, 480, 1);
            dsp::EngineParams p;
            p.mode = mode;
            p.releaseMs = p.fetReleaseMs = 100;
            auto feed = [&](int blocks, float sample) {
                float x[480];
                float* ptr[]{x};
                for (int i = 0; i < blocks; ++i)
                {
                    std::fill_n(x, 480, sample);
                    e.process(ptr, 1, nullptr, 0, false, 480, p);
                }
                return e.getCurrentGrDb();
            };
            compressed &= feed(100, .9f) > 6;
            p.mode = mode == dsp::CompressorMode::Clean ? dsp::CompressorMode::FET : dsp::CompressorMode::Clean;
            feed(1000, 0.f);
            p.mode = mode;
            worst = std::max(worst, feed(1, .01f));
        }
        check("Dormant modes after 10 s silence", compressed && worst < .001, "max GR dB=" + std::to_string(worst));
    }

    {
        dsp::VttCompEngine e;
        e.prepare(48000, 256, 1);
        dsp::EngineParams p;
        p.ratio = 1;
        auto feed = [&](int blocks, bool signal) {
            float peak = 0;
            for (int b = 0; b < blocks; ++b)
            {
                float x[256]{};
                float* ptr[]{x};
                if (signal)
                    for (int i = 0; i < 256; ++i)
                        x[i] = .6f * std::sin(.08f * (b * 256 + i));
                e.process(ptr, 1, nullptr, 0, false, 256, p);
                for (float value : x) peak = std::max(peak, std::abs(value));
            }
            return peak;
        };
        p.colorOn = true;
        feed(20, true);
        p.colorOn = false;
        feed(40, true);
        feed(200, false);
        p.colorOn = true;
        const float peak = feed(4, false);
        check("Color re-enable during silence", peak < 1.e-7f, "peak=" + std::to_string(peak));
    }

    {
        bool aligned = true;
        for (bool external : {false, true})
        {
            dsp::VttCompEngine e;
            e.prepare(48000, 8, 2);
            dsp::EngineParams p;
            p.scListen = true;
            p.scSource = external ? dsp::SidechainSource::External : dsp::SidechainSource::Internal;
            float l[64]{}, r[64]{}, side[64]{};
            l[0] = .25f;
            r[0] = -.25f;
            side[0] = .5f;
            for (int n = 0; n < 64; n += 8)
            {
                float* audio[]{l+n, r+n};
                const float* key[]{side+n};
                e.process(audio, 2, key, 1, external, 8, p);
            }
            for (int n = 0; n < 64; ++n)
            {
                const bool impulse = n == e.getLatencySamples();
                aligned &= l[n] == (impulse ? (external ? .5f : .25f) : 0.f);
                aligned &= r[n] == (impulse ? (external ? .5f : -.25f) : 0.f);
            }
        }
        check("Audition internal and external impulse alignment", aligned, "8-sample blocks");
    }
    return failures;
}

} // namespace vtt::tests

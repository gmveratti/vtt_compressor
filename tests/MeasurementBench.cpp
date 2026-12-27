#include "dsp/ColorStage.h"
#include "dsp/FetCompressor.h"
#include "dsp/OptoCompressor.h"
#include "dsp/VttCompEngine.h"

#include <chrono>
#include <cmath>
#include <complex>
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
constexpr double kPi = 3.14159265358979323846;

double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
double linToDb(double lin) { return 20.0 * std::log10(std::max(std::abs(lin), 1e-12)); }

// Exact single-frequency Goertzel / DFT magnitude (Hann-windowed, normalized to peak sine amplitude)
double measureToneDb(const std::vector<double>& x, double sampleRate, double freqHz)
{
    const size_t N = x.size();
    double re = 0.0, im = 0.0;
    double winSum = 0.0;
    for (size_t n = 0; n < N; ++n)
    {
        const double w = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(n) / static_cast<double>(N - 1)));
        const double ang = 2.0 * kPi * freqHz * static_cast<double>(n) / sampleRate;
        re += x[n] * w * std::cos(ang);
        im -= x[n] * w * std::sin(ang);
        winSum += w;
    }
    const double mag = 2.0 * std::hypot(re, im) / std::max(1.0, winSum);
    return linToDb(mag);
}

// Compute folded alias frequency in [0, sr/2]
double foldedFreq(double freqHz, double sr)
{
    double f = std::fmod(std::abs(freqHz), sr);
    if (f > 0.5 * sr)
        f = sr - f;
    return f;
}

} // namespace

int runMeasurementBench(const std::filesystem::path& outputDir)
{
    std::filesystem::create_directories(outputDir);
    int failures = 0;

    auto check = [&](const std::string& name, bool ok, const std::string& detail) {
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << " -- " << detail << "\n";
        if (!ok)
            ++failures;
    };

    // =========================================================================
    // 1. FET: Stability at extreme limit (20:1, 20 us), Closed-Loop Attack,
    //    I/O Curves (4/8/12/20:1), Punch on synthetic Kick & Snare
    // =========================================================================
    {
        // 1a. Stability & monotonicity at 20:1, 20 us attack
        vtt::dsp::FetCompressor fet;
        fet.prepare(44100.0);
        vtt::dsp::FetCompressor::Params p;
        p.ratioIndex = 3; // 20:1
        p.attackUs   = 20.0f;
        p.releaseMs  = 50.0f;

        const double stepAmp = dbToLin(0.0); // +18 dB above -18 dBFS threshold -> target GR = 17.1 dB
        double prevGr        = 0.0;
        bool monotonic       = true;
        double maxGr         = 0.0;
        for (int n = 0; n < 2000; ++n)
        {
            const double gr = fet.stepGainReductionDb(stepAmp, stepAmp, false, p);
            if (!std::isfinite(gr) || gr + 1e-9 < prevGr)
                monotonic = false;
            prevGr = gr;
            maxGr  = std::max(maxGr, gr);
        }
        const double expectedEq = (1.0 - 1.0 / 20.0) * 18.0; // 17.1 dB
        check("FET Extreme Stability & Monotonicity (20:1, 20us @ 44.1kHz)",
              monotonic && std::abs(maxGr - expectedEq) < 0.05,
              "steadyGR=" + std::to_string(maxGr) + " dB (expected " + std::to_string(expectedEq) + " dB)");

        // 1b. Measure effective closed-loop attack time (63% and 10-90%) at 44.1, 48, 96 kHz
        //     for both constant step and 1 kHz sinusoidal audio
        std::ofstream atkCsv(outputDir / "fet_closed_loop_attack.csv");
        atkCsv << "sample_rate,sample_period_us,stimulus,ratio,nominal_attack_us,t63_us,t10_90_us,steady_gr_db\n";

        for (double sr : {44100.0, 48000.0, 96000.0})
        {
            for (float nomAtk : {20.0f, 100.0f, 800.0f})
            {
                // Constant amplitude step
                vtt::dsp::FetCompressor fStep;
                fStep.prepare(sr);
                vtt::dsp::FetCompressor::Params ps{0, nomAtk, 250.0f, 0.0f, 0.0f, false}; // 4:1
                const double amp    = dbToLin(-6.0); // 12 dB above -18 -> 9.0 dB steady GR
                const double eqGr   = 9.0;
                double t10 = -1.0, t63 = -1.0, t90 = -1.0, finalGr = 0.0;
                for (int n = 0; n < static_cast<int>(sr * 0.05); ++n)
                {
                    const double gr = fStep.stepGainReductionDb(amp, amp, false, ps);
                    const double tUs = 1e6 * static_cast<double>(n + 1) / sr;
                    if (t10 < 0.0 && gr >= 0.10 * eqGr) t10 = tUs;
                    if (t63 < 0.0 && gr >= 0.63212 * eqGr) t63 = tUs;
                    if (t90 < 0.0 && gr >= 0.90 * eqGr) t90 = tUs;
                    finalGr = gr;
                }
                atkCsv << sr << "," << std::fixed << std::setprecision(2) << (1e6 / sr)
                       << ",const_step,4," << nomAtk << "," << t63 << "," << (t90 - t10) << "," << finalGr << "\n";

                // 1 kHz sinusoidal burst
                vtt::dsp::FetCompressor fSine;
                fSine.prepare(sr);
                double sT10 = -1.0, sT63 = -1.0, sT90 = -1.0, sPeakGr = 0.0;
                for (int n = 0; n < static_cast<int>(sr * 0.05); ++n)
                {
                    const double s  = amp * std::sin(2.0 * kPi * 1000.0 * n / sr);
                    const double gr = fSine.stepGainReductionDb(s, s, false, ps);
                    sPeakGr = std::max(sPeakGr, gr);
                }
                fSine.reset();
                for (int n = 0; n < static_cast<int>(sr * 0.05); ++n)
                {
                    const double s  = amp * std::sin(2.0 * kPi * 1000.0 * n / sr);
                    const double gr = fSine.stepGainReductionDb(s, s, false, ps);
                    const double tUs = 1e6 * static_cast<double>(n + 1) / sr;
                    if (sT10 < 0.0 && gr >= 0.10 * sPeakGr) sT10 = tUs;
                    if (sT90 < 0.0 && gr >= 0.90 * sPeakGr) sT90 = tUs;
                    if (sT63 < 0.0 && gr >= 0.63212 * sPeakGr) sT63 = tUs;
                }
                if (!(sPeakGr > 0 && sT10 >= 0 && sT63 >= sT10 && sT90 >= sT63))
                {
                    ++failures;
                    std::cerr << "Invalid FET sine crossings at " << sr << " Hz\n";
                    continue;
                }
                atkCsv << sr << "," << (1e6 / sr) << ",sine_1khz,4," << nomAtk << "," << sT63 << "," << (sT90 - sT10) << "," << sPeakGr << "\n";
            }
        }

        // 1c. FET I/O curves for 4:1, 8:1, 12:1, 20:1
        std::ofstream ioCsv(outputDir / "fet_io_curves.csv");
        ioCsv << "ratio,input_db,output_db,gr_db\n";
        for (int rIdx = 0; rIdx < 4; ++rIdx)
        {
            vtt::dsp::FetCompressor f;
            f.prepare(48000.0);
            vtt::dsp::FetCompressor::Params fp{rIdx, 100.0f, 100.0f, 0.0f, 0.0f, false};
            for (int db = -48; db <= 0; db += 2)
            {
                f.reset();
                const double amp = dbToLin(db);
                double gr = 0.0;
                for (int n = 0; n < 2400; ++n)
                    gr = f.stepGainReductionDb(amp, amp, false, fp);
                ioCsv << vtt::dsp::FetCompressor::ratioFromIndex(rIdx) << "," << db << ","
                      << std::fixed << std::setprecision(4) << (db - gr) << "," << gr << "\n";
            }
        }

        // 1d. FET Punch test on synthetic Kick (55 Hz) vs Snare (220 Hz + 4 kHz snap)
        auto runDrumPeakGr = [](double freq1, double freq2, bool punch) {
            vtt::dsp::FetCompressor f;
            f.prepare(48000.0);
            vtt::dsp::FetCompressor::Params fp{0, 200.0f, 150.0f, 0.0f, 0.0f, punch};
            double maxGr = 0.0;
            for (int n = 0; n < 4800; ++n)
            {
                const double env = std::exp(-static_cast<double>(n) / 1400.0);
                const double s   = 0.5 * env * (0.7 * std::sin(2.0 * kPi * freq1 * n / 48000.0)
                                              + 0.3 * std::sin(2.0 * kPi * freq2 * n / 48000.0));
                maxGr = std::max(maxGr, f.stepGainReductionDb(s, s, false, fp));
            }
            return maxGr;
        };
        const double kickNoPunch  = runDrumPeakGr(55.0, 55.0, false);
        const double kickPunch    = runDrumPeakGr(55.0, 55.0, true);
        const double snareNoPunch = runDrumPeakGr(220.0, 4200.0, false);
        const double snarePunch   = runDrumPeakGr(220.0, 4200.0, true);

        std::ofstream punchCsv(outputDir / "fet_punch_drums.csv");
        punchCsv << "drum,punch,peak_gr_db\n";
        punchCsv << "kick_55hz,0," << kickNoPunch << "\nkick_55hz,1," << kickPunch << "\n";
        punchCsv << "snare_220hz_4200hz,0," << snareNoPunch << "\nsnare_220hz_4200hz,1," << snarePunch << "\n";

        check("FET Punch Reduces Low Kick GR & Preserves/Boosts Snare HF Sensitivity",
              kickPunch < kickNoPunch - 1.5 && snarePunch >= snareNoPunch - 0.5,
              "kick(off/on)=" + std::to_string(kickNoPunch) + "/" + std::to_string(kickPunch)
                  + " dB, snare(off/on)=" + std::to_string(snareNoPunch) + "/" + std::to_string(snarePunch) + " dB");
    }

    // =========================================================================
    // 2. OPTO: Exposure-Dependent Bi-Exponential Recovery (100 ms, 1 s, 5 s pulses)
    //    + Analytical Prototype Verification (T=130ms -> ~555ms, T=500ms -> ~1907ms)
    //    + Short Pauses Between Syllables
    // =========================================================================
    {
        // 2a. Verify analytical prototype formula g(60)=0.5 and 1% tail for T=130 & T=500 ms
        auto findOnePercentMs = [](double T) {
            const double w = vtt::dsp::OptoCompressor::computeWeightForT(T);
            for (int ms = 1; ms <= 10000; ++ms)
            {
                const double g = w * std::exp(-ms / 35.0) + (1.0 - w) * std::exp(-ms / T);
                if (g <= 0.01)
                    return static_cast<double>(ms);
            }
            return 10000.0;
        };
        const double w130  = vtt::dsp::OptoCompressor::computeWeightForT(130.0);
        const double g60   = w130 * std::exp(-60.0 / 35.0) + (1.0 - w130) * std::exp(-60.0 / 130.0);
        const double t1_130 = findOnePercentMs(130.0);
        const double t1_500 = findOnePercentMs(500.0);
        check("Opto Bi-Exponential Prototype (g(60)=0.5, 1% at ~555ms / ~1907ms)",
              std::abs(g60 - 0.5) < 1e-6 && std::abs(t1_130 - 555.0) <= 5.0 && std::abs(t1_500 - 1907.0) <= 10.0,
              "g(60)=" + std::to_string(g60) + ", t1%(130)=" + std::to_string(t1_130)
                  + "ms, t1%(500)=" + std::to_string(t1_500) + "ms");

        // 2b. Test 100 ms, 1 s, and 5 s pulses at 48 kHz with comparable initial GR
        std::ofstream optoCsv(outputDir / "opto_exposure_recovery.csv");
        optoCsv << "pulse_ms,initial_gr_db,locked_T_ms,t50_ms,t1pct_ms\n";

        double tail100 = 0.0, tail1000 = 0.0, tail5000 = 0.0;
        double half100 = 0.0, half1000 = 0.0, half5000 = 0.0;

        for (int pulseMs : {100, 1000, 5000})
        {
            vtt::dsp::OptoCompressor opto;
            opto.prepare(48000.0);
            vtt::dsp::OptoCompressor::Params op{65.0f, 1.0f, false};

            const double amp = dbToLin(-6.0);
            const int nPulse = static_cast<int>(48.0 * pulseMs);
            double grAtRelease = 0.0;
            for (int n = 0; n < nPulse; ++n)
                grAtRelease = opto.stepGainReductionDb(amp, op);

            double t50 = -1.0, t1 = -1.0;
            double lockedT = 0.0;
            const int nRel = static_cast<int>(48000 * 6); // 6 seconds free recovery
            for (int n = 0; n < nRel; ++n)
            {
                const double gr  = opto.stepGainReductionDb(0.0, op);
                if (n == 0)
                    lockedT = opto.getCurrentSlowTauMs();
                const double tMs = 1000.0 * static_cast<double>(n + 1) / 48000.0;
                const double frac = gr / std::max(1e-6, grAtRelease);
                if (t50 < 0.0 && frac <= 0.50) t50 = tMs;
                if (t1 < 0.0 && frac <= 0.01) t1 = tMs;
            }

            optoCsv << pulseMs << "," << std::fixed << std::setprecision(3)
                    << grAtRelease << "," << lockedT << "," << t50 << "," << t1 << "\n";

            if (pulseMs == 100)  { half100  = t50; tail100  = t1; }
            if (pulseMs == 1000) { half1000 = t50; tail1000 = t1; }
            if (pulseMs == 5000) { half5000 = t50; tail5000 = t1; }
        }

        check("Opto Exposure Memory Prolongs 1% Tail (100ms < 1s < 5s) While Keeping ~60ms Half-Recovery",
              tail100 < tail1000 && tail1000 < tail5000
                  && std::abs(half100 - 60.0) < 3.0 && std::abs(half1000 - 60.0) < 3.0 && std::abs(half5000 - 60.0) < 3.0,
              "t50(ms)=[" + std::to_string(half100) + "," + std::to_string(half1000) + "," + std::to_string(half5000)
                  + "], t1%(ms)=[" + std::to_string(tail100) + "," + std::to_string(tail1000) + "," + std::to_string(tail5000) + "]");

        // 2c. Short pauses between syllables (5 x 200 ms bursts with 80 ms gaps) -> continuous GR, no clicks
        vtt::dsp::OptoCompressor optoSyl;
        optoSyl.prepare(48000.0);
        vtt::dsp::OptoCompressor::Params op{60.0f, 1.0f, false};
        std::ofstream sylCsv(outputDir / "opto_syllables.csv");
        sylCsv << "time_ms,input_db,gr_db,exposure_mem\n";

        double maxStepJumpDb = 0.0;
        double prevGr        = 0.0;
        const int totalSamps = 48000 * 2;
        for (int n = 0; n < totalSamps; ++n)
        {
            const int cyclePos = n % (48 * 280);
            const bool active  = cyclePos < (48 * 200);
            const double amp   = active ? dbToLin(-8.0) : dbToLin(-48.0);
            const double gr    = optoSyl.stepGainReductionDb(amp, op);
            maxStepJumpDb      = std::max(maxStepJumpDb, std::abs(gr - prevGr));
            prevGr             = gr;
            if (n % 240 == 0) // every 5 ms
                sylCsv << (1000.0 * n / 48000.0) << "," << (active ? -8.0 : -48.0) << ","
                       << gr << "," << optoSyl.getExposureMemory() << "\n";
        }
        check("Opto Syllable Pauses Continuous State Transitions",
              maxStepJumpDb < 0.05,
              "maxPerSampleGrJump=" + std::to_string(maxStepJumpDb) + " dB");
    }

    // =========================================================================
    // 3. COLOR STAGE: Small-Signal Unity Gain, DC Compensation,
    //    H2-H7 Harmonics @ 1 kHz, 2-Tone IMD, 1x vs 2x vs 4x Aliasing/CPU/Latency
    // =========================================================================
    {
        // 3a. Small-signal normalization & DC offset check
        double maxSmallSigErrDb = 0.0;
        double maxAsymDc        = 0.0;
        for (auto topo : {vtt::dsp::ColorStage::Topology::Symmetric, vtt::dsp::ColorStage::Topology::Asymmetric})
        {
            vtt::dsp::ColorStage cs;
            cs.prepare(48000.0, 4);
            vtt::dsp::ColorStage::Params cp{true, topo, 80.0f, 0.0f};

            const double tinyAmp = dbToLin(-60.0);
            double sum = 0.0;
            std::vector<double> out(4096);
            for (int n = 0; n < 4096; ++n)
            {
                double l = tinyAmp * std::sin(2.0 * kPi * 1000.0 * n / 48000.0);
                double r = l;
                cs.processSample(l, r, cp);
                out[static_cast<size_t>(n)] = l;
                if (n >= 1024) sum += l;
            }
            const std::vector<double> steady(out.begin() + 1024, out.end());
            const double outDb = measureToneDb(steady, 48000.0, 1000.0);
            maxSmallSigErrDb   = std::max(maxSmallSigErrDb, std::abs(outDb - (-60.0)));
            if (topo == vtt::dsp::ColorStage::Topology::Asymmetric)
                maxAsymDc = std::abs(sum / 3072.0);
        }
        check("ColorStage Small-Signal Normalization (-60 dBFS) & Asymmetric DC Compensation",
              maxSmallSigErrDb < 0.05 && maxAsymDc < 1e-4,
              "maxSmallSigErr=" + std::to_string(maxSmallSigErrDb) + " dB, asymDC=" + std::to_string(maxAsymDc));

        // 3b. H2-H7 harmonics at 1 kHz (Color OFF, Symmetric, Asymmetric @ -18 dBFS & -6 dBFS)
        std::ofstream harmCsv(outputDir / "color_harmonics_1khz.csv");
        harmCsv << "config,input_dbfs,H1_db,H2_db,H3_db,H4_db,H5_db,H6_db,H7_db\n";

        double symH2 = -200.0, symH3 = -200.0, asymH2 = -200.0, asymH3 = -200.0;

        struct HarmCfg { const char* name; bool on; vtt::dsp::ColorStage::Topology topo; float drive; double inDb; };
        const std::vector<HarmCfg> cfgs = {
            {"color_off", false, vtt::dsp::ColorStage::Topology::Symmetric, 0.0f, -18.0},
            {"sym_drive75", true, vtt::dsp::ColorStage::Topology::Symmetric, 75.0f, -18.0},
            {"asym_drive75", true, vtt::dsp::ColorStage::Topology::Asymmetric, 75.0f, -18.0},
            {"sym_drive75_hot", true, vtt::dsp::ColorStage::Topology::Symmetric, 75.0f, -6.0},
            {"asym_drive75_hot", true, vtt::dsp::ColorStage::Topology::Asymmetric, 75.0f, -6.0}
        };

        for (const auto& c : cfgs)
        {
            vtt::dsp::ColorStage cs;
            cs.prepare(48000.0, 4);
            vtt::dsp::ColorStage::Params cp{c.on, c.topo, c.drive, 0.0f};
            const double amp = dbToLin(c.inDb);
            constexpr int N = 16384;
            std::vector<double> out(N);
            for (int n = 0; n < N; ++n)
            {
                double l = amp * std::sin(2.0 * kPi * 1000.0 * n / 48000.0);
                double r = l;
                cs.processSample(l, r, cp);
                out[static_cast<size_t>(n)] = l;
            }
            const std::vector<double> steady(out.begin() + 2048, out.end());
            harmCsv << c.name << "," << c.inDb;
            for (int h = 1; h <= 7; ++h)
            {
                const double hDb = measureToneDb(steady, 48000.0, 1000.0 * h);
                harmCsv << "," << std::fixed << std::setprecision(2) << hDb;
                if (std::string(c.name) == "sym_drive75_hot")
                {
                    if (h == 2) symH2 = hDb;
                    if (h == 3) symH3 = hDb;
                }
                if (std::string(c.name) == "asym_drive75_hot")
                {
                    if (h == 2) asymH2 = hDb;
                    if (h == 3) asymH3 = hDb;
                }
            }
            harmCsv << "\n";
        }
        check("ColorStage Harmonics H2-H7 (Sym=Odd Dominant, Asym=Even+Odd)",
              symH3 > symH2 + 25.0 && asymH2 > symH2 + 25.0,
              "sym(H2/H3)=" + std::to_string(symH2) + "/" + std::to_string(symH3)
                  + " dB, asym(H2/H3)=" + std::to_string(asymH2) + "/" + std::to_string(asymH3) + " dB");

        // 3c. Two-tone IMD (1000 Hz + 1200 Hz at -12 dBFS each; measure 200 Hz diff & 800/1400 Hz 3rd-order IMD)
        std::ofstream imdCsv(outputDir / "color_imd_twotone.csv");
        imdCsv << "config,f1_1000hz_db,f2_1200hz_db,imd2_200hz_db,imd3_800hz_db,imd3_1400hz_db\n";
        for (const auto& c : {cfgs[0], cfgs[1], cfgs[2]})
        {
            vtt::dsp::ColorStage cs;
            cs.prepare(48000.0, 4);
            vtt::dsp::ColorStage::Params cp{c.on, c.topo, c.drive, 0.0f};
            const double amp = dbToLin(-12.0);
            constexpr int N = 16384;
            std::vector<double> out(N);
            for (int n = 0; n < N; ++n)
            {
                double l = amp * (std::sin(2.0 * kPi * 1000.0 * n / 48000.0)
                                + std::sin(2.0 * kPi * 1200.0 * n / 48000.0));
                double r = l;
                cs.processSample(l, r, cp);
                out[static_cast<size_t>(n)] = l;
            }
            const std::vector<double> steady(out.begin() + 2048, out.end());
            imdCsv << c.name << "," << std::fixed << std::setprecision(2)
                   << measureToneDb(steady, 48000.0, 1000.0) << ","
                   << measureToneDb(steady, 48000.0, 1200.0) << ","
                   << measureToneDb(steady, 48000.0, 200.0) << ","
                   << measureToneDb(steady, 48000.0, 800.0) << ","
                   << measureToneDb(steady, 48000.0, 1400.0) << "\n";
        }

        // 3d. Offline 1x vs 2x vs 4x Oversampling Comparison: Aliasing (9973 Hz @ -6 dBFS), CPU, Latency
        std::ofstream osCsv(outputDir / "color_oversampling_comparison.csv");
        osCsv << "os_factor,reported_latency_samples,measured_impulse_delay,alias_3f_db,alias_5f_db,cpu_10s_ms\n";

        double alias1x = 0.0, alias4x = 0.0;
        bool latencyExact = true;

        for (int os : {1, 2, 4})
        {
            // Impulse delay measurement (with Color ON at 0% drive or bypassed to measure filter delay)
            vtt::dsp::ColorStage csImp;
            csImp.prepare(48000.0, os);
            vtt::dsp::ColorStage::Params cpLin{true, vtt::dsp::ColorStage::Topology::Symmetric, 0.0f, 0.0f};
            int peakIdx = 0;
            double peakVal = -1.0;
            for (int n = 0; n < 64; ++n)
            {
                double l = (n == 0) ? 1.0 : 0.0;
                double r = l;
                csImp.processSample(l, r, cpLin);
                if (std::abs(l) > peakVal)
                {
                    peakVal = std::abs(l);
                    peakIdx = n;
                }
            }
            if (peakIdx != csImp.getLatencySamples())
                latencyExact = false;

            // Aliasing test: 9973 Hz sine @ -6 dBFS, 80% Symmetric Drive
            // 3*f = 29919 Hz -> folds to 18081 Hz; 5*f = 49865 Hz -> folds to 1865 Hz
            vtt::dsp::ColorStage cs;
            cs.prepare(48000.0, os);
            vtt::dsp::ColorStage::Params cpHot{true, vtt::dsp::ColorStage::Topology::Symmetric, 80.0f, 0.0f};
            const double amp = dbToLin(-6.0);
            constexpr int N = 16384;
            std::vector<double> out(N);
            for (int n = 0; n < N; ++n)
            {
                double l = amp * std::sin(2.0 * kPi * 9973.0 * n / 48000.0);
                double r = l;
                cs.processSample(l, r, cpHot);
                out[static_cast<size_t>(n)] = l;
            }
            const std::vector<double> steady(out.begin() + 2048, out.end());
            const double a3 = measureToneDb(steady, 48000.0, foldedFreq(3.0 * 9973.0, 48000.0));
            const double a5 = measureToneDb(steady, 48000.0, foldedFreq(5.0 * 9973.0, 48000.0));

            // CPU timing for 10 seconds stereo (480,000 samples)
            const auto t0 = std::chrono::steady_clock::now();
            double sink = 0.0;
            for (int n = 0; n < 480000; ++n)
            {
                double l = 0.25;
                double r = -0.25;
                cs.processSample(l, r, cpHot);
                sink += l;
            }
            const auto t1 = std::chrono::steady_clock::now();
            const double cpuMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
            (void)sink;

            osCsv << os << "," << cs.getLatencySamples() << "," << peakIdx << ","
                  << std::fixed << std::setprecision(2) << a3 << "," << a5 << "," << cpuMs << "\n";

            if (os == 1) alias1x = a3;
            if (os == 4) alias4x = a3;
        }

        check("ColorStage 4x Oversampling Suppresses Aliasing & Matches Impulse Latency",
              latencyExact && alias4x < alias1x - 25.0,
              "alias3f(1x)=" + std::to_string(alias1x) + " dB -> alias3f(4x)=" + std::to_string(alias4x)
                  + " dB, latencyExact=" + std::to_string(latencyExact));
    }

    return failures;
}

} // namespace vtt::tests

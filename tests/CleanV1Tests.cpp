#include "dsp/CleanV1.h"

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
struct TestResult
{
    std::string name;
    bool passed = false;
    std::string details;
};

double dbToLin(double db)
{
    return std::pow(10.0, db / 20.0);
}

double linToDb(double lin)
{
    return 20.0 * std::log10(std::max(std::abs(lin), 1e-12));
}

// Independent mathematical reference implementation (does not call CleanV1 helpers)
std::vector<double> runIndependentReference(const std::vector<float>& input,
                                            double sampleRate,
                                            double thresholdDb,
                                            double ratio,
                                            double kneeDb,
                                            double attackMs,
                                            double releaseMs)
{
    const double s      = 1.0 - 1.0 / ratio;
    const double aAtk   = std::exp(-1.0 / (0.001 * attackMs * sampleRate));
    const double aRel   = std::exp(-1.0 / (0.001 * releaseMs * sampleRate));
    double gr           = 0.0;
    std::vector<double> grTrace(input.size(), 0.0);

    for (size_t i = 0; i < input.size(); ++i)
    {
        const double pk   = std::max(std::abs(static_cast<double>(input[i])), 1e-9);
        const double inDb = 20.0 * std::log10(pk);
        const double x    = inDb - thresholdDb;
        double target     = 0.0;
        if (kneeDb <= 0.0)
        {
            target = s * std::max(0.0, x);
        }
        else if (x <= -0.5 * kneeDb)
        {
            target = 0.0;
        }
        else if (x >= 0.5 * kneeDb)
        {
            target = s * x;
        }
        else
        {
            const double u = x + 0.5 * kneeDb;
            target         = s * (u * u) / (2.0 * kneeDb);
        }
        const double a = (target > gr) ? aAtk : aRel;
        gr             = a * gr + (1.0 - a) * target;
        grTrace[i]     = gr;
    }
    return grTrace;
}

} // namespace

int runCleanV1Tests(const std::filesystem::path& outputDir)
{
    std::filesystem::create_directories(outputDir);
    std::vector<TestResult> results;

    auto record = [&](const std::string& name, bool ok, const std::string& details) {
        results.push_back({name, ok, details});
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << " -- " << details << "\n";
    };

    // -------------------------------------------------------------------------
    // 1. Mandatory 48 kHz Reference Test (block sizes: 1, 64, 257, 1024, variable)
    // -------------------------------------------------------------------------
    {
        constexpr double sr = 48000.0;
        constexpr int N1    = 48000;
        constexpr int N2    = 48000;
        constexpr int N     = N1 + N2;

        const float ampHi = static_cast<float>(dbToLin(-6.0));
        const float ampLo = static_cast<float>(dbToLin(-30.0));

        std::vector<float> stimulus(N);
        for (int i = 0; i < N1; ++i)
            stimulus[i] = ampHi;
        for (int i = N1; i < N; ++i)
            stimulus[i] = ampLo;

        const auto refGr = runIndependentReference(stimulus, sr, -18.0, 4.0, 0.0, 10.0, 100.0);

        vtt::clean_v1::Params p;
        p.thresholdDb = -18.0f;
        p.ratio       = 4.0f;
        p.kneeDb      = 0.0f;
        p.attackMs    = 10.0f;
        p.releaseMs   = 100.0f;

        const std::vector<int> blockModes = {1, 64, 257, 1024, -1}; // -1 = variable block sizes
        bool allBlocksOk                  = true;
        double maxErrVsRefDb              = 0.0;

        std::ofstream csv(outputDir / "clean_v1_reference_48k.csv");
        csv << "block_mode,sample_index,time_ms,input_db,measured_gr_db,reference_gr_db,expected_db,error_vs_ref_db\n";

        for (int mode : blockModes)
        {
            std::vector<float> chL = stimulus;
            std::vector<float> chR = stimulus;

            vtt::clean_v1::Compressor comp;
            comp.prepare(sr, 1024, 2);

            int pos              = 0;
            int varSizes[]       = {1, 13, 64, 127, 257, 512, 3, 1024, 37, 91};
            int varIdx           = 0;
            while (pos < N)
            {
                int bs = (mode > 0) ? mode : varSizes[varIdx++ % 10];
                bs     = std::min(bs, N - pos);
                float* ptrs[2] = {chL.data() + pos, chR.data() + pos};
                comp.process(ptrs, bs, p);
                pos += bs;
            }

            auto measuredGrAt = [&](int idx) {
                const double inDb  = linToDb(stimulus[idx]);
                const double outDb = linToDb(chL[idx]);
                return inDb - outDb;
            };

            const double gr480   = measuredGrAt(479);        // after 480 samples (0-indexed 479)
            const double gr48000 = measuredGrAt(47999);      // end of first second
            const double gr52800 = measuredGrAt(48000 + 4799); // after 4800 samples of 2nd part

            const double err480   = std::abs(gr480 - 5.689);
            const double err48000 = std::abs(gr48000 - 9.000);
            const double err52800 = std::abs(gr52800 - 3.311);

            for (int i = 0; i < N; ++i)
            {
                const double mGr = linToDb(stimulus[i]) - linToDb(chL[i]);
                maxErrVsRefDb    = std::max(maxErrVsRefDb, std::abs(mGr - refGr[i]));
            }

            if (err480 > 0.02 || err48000 > 0.02 || err52800 > 0.02)
                allBlocksOk = false;

            const std::string modeLabel = (mode > 0) ? std::to_string(mode) : "variable";
            auto writeRow = [&](int idx, double expected) {
                const double mGr = measuredGrAt(idx);
                csv << modeLabel << "," << (idx + 1) << "," << std::fixed << std::setprecision(4)
                    << (1000.0 * (idx + 1) / sr) << "," << linToDb(stimulus[idx]) << ","
                    << mGr << "," << refGr[idx] << "," << expected << "," << std::abs(mGr - refGr[idx]) << "\n";
            };
            writeRow(479, 5.689);
            writeRow(47999, 9.000);
            writeRow(48000 + 4799, 3.311);
        }

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(6)
            << "maxErrVsIndependentRef=" << maxErrVsRefDb << " dB across blocks {1,64,257,1024,var}";
        record("CleanV1 Mandatory 48kHz Reference + Block Invariance",
               allBlocksOk && maxErrVsRefDb < 1e-4,
               oss.str());
    }

    // -------------------------------------------------------------------------
    // 2. Unity Gain with Ratio 1:1 after reset
    // -------------------------------------------------------------------------
    {
        vtt::clean_v1::Compressor comp;
        comp.prepare(48000.0, 256, 2);

        // First compress heavily so internal state is non-zero
        vtt::clean_v1::Params heavy{-30.0f, 10.0f, 0.0f, 1.0f, 50.0f};
        std::vector<float> a(256, 0.5f), b(256, -0.5f);
        float* ptrs[2] = {a.data(), b.data()};
        comp.process(ptrs, 256, heavy);

        // Reset and run ratio 1:1
        comp.reset();
        vtt::clean_v1::Params unity{-40.0f, 1.0f, 12.0f, 5.0f, 50.0f};
        std::vector<float> origL(512), origR(512);
        for (int i = 0; i < 512; ++i)
        {
            origL[i] = 0.7f * std::sin(2.0f * 3.14159265f * 440.0f * i / 48000.0f);
            origR[i] = 0.4f * std::cos(2.0f * 3.14159265f * 880.0f * i / 48000.0f);
        }
        auto procL = origL;
        auto procR = origR;
        float* uPtrs[2] = {procL.data(), procR.data()};
        comp.process(uPtrs, 512, unity);

        double maxDiff = 0.0;
        for (int i = 0; i < 512; ++i)
        {
            maxDiff = std::max(maxDiff, std::abs(static_cast<double>(procL[i] - origL[i])));
            maxDiff = std::max(maxDiff, std::abs(static_cast<double>(procR[i] - origR[i])));
        }
        record("CleanV1 Unity Gain (Ratio 1:1 after reset)", maxDiff == 0.0,
               "maxAbsDiff=" + std::to_string(maxDiff));
    }

    // -------------------------------------------------------------------------
    // 3. Static Curve Accuracy: 121 levels (-60 to 0 dBFS, 0.5 dB step)
    //    for knee = 0, 6, 24 dB, max steady-state error <= 0.05 dB
    // -------------------------------------------------------------------------
    {
        const std::vector<float> knees = {0.0f, 6.0f, 24.0f};
        double overallMaxErr           = 0.0;
        bool allKneesOk                = true;

        std::ofstream csv(outputDir / "clean_v1_static_curve_121pts.csv");
        csv << "knee_db,input_db,expected_out_db,measured_out_db,error_db\n";

        for (float knee : knees)
        {
            vtt::clean_v1::Params p{-18.0f, 4.0f, knee, 0.5f, 10.0f};
            for (int idx = 0; idx <= 120; ++idx)
            {
                const double inDb = -60.0 + 0.5 * idx;
                const float amp   = static_cast<float>(dbToLin(inDb));

                vtt::clean_v1::Compressor comp;
                comp.prepare(48000.0, 1024, 1);
                std::vector<float> buf(4800, amp); // 100 ms steady state (>> 0.5 ms attack)
                float* ptr = buf.data();
                comp.process(&ptr, static_cast<int>(buf.size()), p);

                const double measuredOutDb = linToDb(buf.back());
                const double expectedOutDb = vtt::clean_v1::computeStaticOutputDb(inDb, p.thresholdDb, p.ratio, p.kneeDb);
                const double err           = std::abs(measuredOutDb - expectedOutDb);
                overallMaxErr              = std::max(overallMaxErr, err);
                if (err > 0.05)
                    allKneesOk = false;

                csv << knee << "," << std::fixed << std::setprecision(4)
                    << inDb << "," << expectedOutDb << "," << measuredOutDb << "," << err << "\n";
            }
        }

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(6) << "maxSteadyStateErr=" << overallMaxErr << " dB (limit 0.05 dB)";
        record("CleanV1 121-Point Curve (Knee 0, 6, 24 dB)", allKneesOk, oss.str());
    }

    // -------------------------------------------------------------------------
    // 4. Continuity at Knee Boundaries (C0 & C1 check)
    // -------------------------------------------------------------------------
    {
        bool contOk = true;
        double maxJump = 0.0;
        double maxSlopeJump = 0.0;
        const double eps = 1e-4;
        for (double knee : {6.0, 24.0})
        {
            const double thresh = -18.0;
            const double ratio  = 4.0;
            for (double edge : {thresh - 0.5 * knee, thresh + 0.5 * knee})
            {
                const double left  = vtt::clean_v1::computeStaticGainReductionDb(edge - eps, thresh, ratio, knee);
                const double mid   = vtt::clean_v1::computeStaticGainReductionDb(edge, thresh, ratio, knee);
                const double right = vtt::clean_v1::computeStaticGainReductionDb(edge + eps, thresh, ratio, knee);
                const double jump  = std::max(std::abs(mid - left), std::abs(right - mid));
                const double slopeL = (mid - left) / eps;
                const double slopeR = (right - mid) / eps;
                const double sJump  = std::abs(slopeR - slopeL);
                maxJump             = std::max(maxJump, jump);
                maxSlopeJump        = std::max(maxSlopeJump, sJump);
                if (jump > 1e-3 || sJump > 1e-3)
                    contOk = false;
            }
        }
        std::ostringstream oss;
        oss << "maxValJump=" << maxJump << ", maxSlopeJump=" << maxSlopeJump;
        record("CleanV1 Knee Boundary C0/C1 Continuity", contOk, oss.str());
    }

    // -------------------------------------------------------------------------
    // 5. Stereo Image Preservation (peak in Left channel only)
    // -------------------------------------------------------------------------
    {
        vtt::clean_v1::Compressor comp;
        comp.prepare(48000.0, 512, 2);
        vtt::clean_v1::Params p{-18.0f, 4.0f, 0.0f, 1.0f, 50.0f};

        std::vector<float> chL(2048, static_cast<float>(dbToLin(-6.0)));
        std::vector<float> chR(2048, static_cast<float>(dbToLin(-24.0)));
        float* ptrs[2] = {chL.data(), chR.data()};
        comp.process(ptrs, 2048, p);

        const double gainLDb = linToDb(chL.back()) - (-6.0);
        const double gainRDb = linToDb(chR.back()) - (-24.0);
        const double diffDb  = std::abs(gainLDb - gainRDb);
        record("CleanV1 Stereo Image Preservation (Single-Channel Peak)",
               diffDb < 1e-4 && gainLDb < -8.9,
               "gainL=" + std::to_string(gainLDb) + " dB, gainR=" + std::to_string(gainRDb) + " dB");
    }

    int failures = 0;
    for (const auto& r : results)
        if (!r.passed)
            ++failures;

    std::cout << "\nCleanV1 Suite: " << (results.size() - failures) << "/" << results.size() << " passed.\n";
    return failures;
}

} // namespace vtt::tests

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>

namespace
{

void saveComponentSnapshot(juce::Component& comp, int width, int height, const std::filesystem::path& path)
{
    comp.setBounds(0, 0, width, height);
    comp.resized();
    auto img = comp.createComponentSnapshot(comp.getLocalBounds(), true, 1.0f);

    std::filesystem::create_directories(path.parent_path());
    juce::File outFile(path.string());
    if (outFile.existsAsFile())
        outFile.deleteFile();
    if (auto stream = outFile.createOutputStream())
    {
        juce::PNGImageFormat png;
        png.writeImageToStream(img, *stream);
    }
}

void feedDemoSignal(vtt::plugin::VttCompAudioProcessor& proc, double sr, int numBlocks, int blockSize)
{
    juce::AudioBuffer<float> buf(2, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    for (int b = 0; b < numBlocks; ++b)
    {
        // Alternating bursts and quiet passages so history graph shows rich transients & GR
        const bool burst = ((b / 10) % 2) == 0;
        const float env  = burst ? 0.65f : 0.08f;
        for (int n = 0; n < blockSize; ++n)
        {
            const float s = env * static_cast<float>(std::sin(phase));
            buf.setSample(0, n, s);
            buf.setSample(1, n, s * 0.9f);
            phase += 2.0 * 3.14159265358979323846 * 440.0 / sr;
        }
        proc.processBlock(buf, midi);
    }
}

} // namespace

int main(int argc, char** argv)
{
    std::filesystem::path screenshotsDir = "screenshots";
    std::filesystem::path outputDir      = "measurements";
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::string(argv[i]) == "--screenshots-dir")
            screenshotsDir = argv[i + 1];
        else if (std::string(argv[i]) == "--output-dir")
            outputDir = argv[i + 1];
    }

    juce::ScopedJuceInitialiser_GUI juceInit;
    int failures = 0;

    auto check = [&](const std::string& name, bool ok, const std::string& detail) {
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << " -- " << detail << std::endl;
        if (!ok)
            ++failures;
    };

    // 1. TransferCurve dB <-> Pixel round-trip & edge gesture tests
    {
        const juce::Rectangle<float> plot(34.0f, 24.0f, 380.0f, 340.0f);
        double maxErr = 0.0;
        for (int i = -60; i <= 0; ++i)
        {
            const double db  = static_cast<double>(i);
            const double x   = vtt::ui::TransferCurveComponent::dbToX(db, plot);
            const double dbX = vtt::ui::TransferCurveComponent::xToDb(x, plot);
            const double y   = vtt::ui::TransferCurveComponent::dbToY(db, plot);
            const double dbY = vtt::ui::TransferCurveComponent::yToDb(y, plot);
            maxErr = std::max(maxErr, std::max(std::abs(db - dbX), std::abs(db - dbY)));
        }
        check("UI TransferCurve dB<->Pixel Round-Trip", maxErr < 1e-9, "maxErr=" + std::to_string(maxErr));

        // Edge gestures: threshold at 0 dBFS and -60 dBFS must never divide by zero or produce NaN
        const double rAtZero = vtt::ui::TransferCurveComponent::computeRatioFromHandlePoint(0.0, 0.0, 0.0);
        const double rAtMin  = vtt::ui::TransferCurveComponent::computeRatioFromHandlePoint(-60.0, -42.0, -59.0);
        const bool edgeOk    = std::isfinite(rAtZero) && rAtZero >= 1.0 && rAtZero <= 20.0
                               && std::isfinite(rAtMin) && rAtMin >= 1.0 && rAtMin <= 20.0;
        check("UI TransferCurve Extreme Handle Gestures (No Div-By-Zero)", edgeOk,
              "rAtZero=" + std::to_string(rAtZero) + ", rAtMin=" + std::to_string(rAtMin));
    }

    // 2. Graph vs DSP Consistency + State Persistence + Multi-instance Independence
    {
        vtt::plugin::VttCompAudioProcessor p1;
        vtt::plugin::VttCompAudioProcessor p2;
        p1.prepareToPlay(48000.0, 256);
        p2.prepareToPlay(48000.0, 256);

        // Set p1 to Vocal Forward preset, leave p2 at Default
        p1.setCurrentProgram(2);
        const float th1 = p1.getApvts().getRawParameterValue(vtt::plugin::param_ids::kThreshold)->load();
        const float th2 = p2.getApvts().getRawParameterValue(vtt::plugin::param_ids::kThreshold)->load();
        check("Plugin Multi-Instance Independence", std::abs(th1 - th2) > 1.0f,
              "p1.thresh=" + std::to_string(th1) + ", p2.thresh=" + std::to_string(th2));

        // Save p1 state and restore into p2
        juce::MemoryBlock stateBlock;
        p1.getStateInformation(stateBlock);
        p2.setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
        const float th2Restored = p2.getApvts().getRawParameterValue(vtt::plugin::param_ids::kThreshold)->load();
        check("Plugin Versioned State Save/Restore", std::abs(th1 - th2Restored) < 1e-4f,
              "restoredThresh=" + std::to_string(th2Restored));

        // Graph vs DSP consistency in Clean mode
        vtt::ui::TransferCurveComponent curve(p1.getApvts());
        double maxGraphDspDiff = 0.0;
        const double thresh = p1.getApvts().getRawParameterValue(vtt::plugin::param_ids::kThreshold)->load();
        const double ratio  = p1.getApvts().getRawParameterValue(vtt::plugin::param_ids::kRatio)->load();
        const double knee   = p1.getApvts().getRawParameterValue(vtt::plugin::param_ids::kKnee)->load();
        for (int i = -60; i <= 0; ++i)
        {
            const double gOut = curve.evaluateStaticOutputDb(static_cast<double>(i));
            const double dOut = vtt::clean_v1::computeStaticOutputDb(static_cast<double>(i), thresh, ratio, knee);
            maxGraphDspDiff = std::max(maxGraphDspDiff, std::abs(gOut - dOut));
        }
        check("UI Graph vs DSP Exact Consistency", maxGraphDspDiff < 1e-12,
              "maxDiff=" + std::to_string(maxGraphDspDiff));
    }

    // 3. Closed vs Open Editor Audio Identicality + CPU Benchmark + Screenshots
    {
        vtt::plugin::VttCompAudioProcessor proc;
        proc.prepareToPlay(48000.0, 256);
        proc.setCurrentProgram(1); // Vocal Gentle

        // Identical, precomputed stereo input. Never process a previous output as input.
        constexpr int blockSize = 256, sampleCount = 480000;
        juce::AudioBuffer<float> source(2, sampleCount), reference(2, sampleCount);
        for (int n = 0; n < sampleCount; ++n)
        {
            const auto phase = 2.0 * 3.14159265358979323846 * n / 48000.0;
            source.setSample(0, n, static_cast<float>(0.5 * std::sin(440 * phase)));
            source.setSample(1, n, static_cast<float>(0.4 * std::sin(330 * phase)));
        }

        struct Result { double dspMs = 0, paintMs = 0; int frames = 0; bool identical = true; };
        auto measure = [&](vtt::plugin::VttCompAudioProcessor& processor,
                           vtt::plugin::VttCompAudioProcessorEditor* view) {
            using Clock = std::chrono::steady_clock;
            Result result;
            processor.setCurrentProgram(1);
            processor.prepareToPlay(48000.0, blockSize);
            juce::AudioBuffer<float> block(2, blockSize);
            juce::MidiBuffer midi;
            // Prime both runs equally. Warm-up does not enter the timings.
            feedDemoSignal(processor, 48000, 64, blockSize);
            for (int offset = 0; offset < sampleCount; offset += blockSize)
            {
                for (int ch = 0; ch < 2; ++ch)
                    block.copyFrom(ch, 0, source, ch, offset, blockSize);
                const auto start = Clock::now();
                processor.processBlock(block, midi);
                result.dspMs += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
                for (int ch = 0; ch < 2; ++ch)
                {
                    if (!view)
                        reference.copyFrom(ch, offset, block, ch, 0, blockSize);
                    else
                        result.identical &= std::equal(block.getReadPointer(ch), block.getReadPointer(ch) + blockSize,
                                                       reference.getReadPointer(ch, offset));
                }
                // One full offscreen render per 1600 samples (30 fps at 48 kHz).
                if (view && offset + blockSize >= (result.frames + 1) * 1600)
                {
                    const auto draw = Clock::now();
                    view->pumpTelemetryNow();
                    const auto snapshot = view->createComponentSnapshot(view->getLocalBounds());
                    result.paintMs += std::chrono::duration<double, std::milli>(Clock::now() - draw).count();
                    if (snapshot.isValid()) ++result.frames;
                }
            }
            return result;
        };
        const auto closed = measure(proc, nullptr);

        // Open Editor, feed signal, capture screenshots at 1080x620 and 860x520
        std::unique_ptr<vtt::plugin::VttCompAudioProcessorEditor> editor(
            dynamic_cast<vtt::plugin::VttCompAudioProcessorEditor*>(proc.createEditor()));
        check("Plugin Editor Creation", editor != nullptr, "VttCompAudioProcessorEditor instantiated");

        if (editor)
        {
            feedDemoSignal(proc, 48000.0, 240, 256);
            editor->pumpTelemetryNow();
            editor->getTransferCurve().setLiveReadings(-10.0f, 3.8f);

            saveComponentSnapshot(*editor, 1080, 620, screenshotsDir / "vtt_comp_clean_1080x620.png");
            saveComponentSnapshot(*editor, 860, 520, screenshotsDir / "vtt_comp_clean_860x520.png");

            editor->setSidechainPanelExpanded(true);
            saveComponentSnapshot(*editor, 1080, 620, screenshotsDir / "vtt_comp_clean_sidechain_1080x620.png");
            editor->setSidechainPanelExpanded(false);

            // Switch to FET mode with Color ON and capture screenshot
            if (auto* mp = proc.getApvts().getParameter(vtt::plugin::param_ids::kMode))
                mp->setValueNotifyingHost(mp->convertTo0to1(1.0f));
            if (auto* cp = proc.getApvts().getParameter(vtt::plugin::param_ids::kColorOn))
                cp->setValueNotifyingHost(1.0f);
            feedDemoSignal(proc, 48000.0, 120, 256);
            editor->pumpTelemetryNow();
            saveComponentSnapshot(*editor, 1080, 620, screenshotsDir / "vtt_comp_fet_1080x620.png");

            // Switch to Opto mode and capture screenshot
            if (auto* mp = proc.getApvts().getParameter(vtt::plugin::param_ids::kMode))
                mp->setValueNotifyingHost(mp->convertTo0to1(2.0f));
            feedDemoSignal(proc, 48000.0, 120, 256);
            editor->pumpTelemetryNow();
            saveComponentSnapshot(*editor, 1080, 620, screenshotsDir / "vtt_comp_opto_1080x620.png");

            // Return to Clean mode for Clean CPU benchmark
            if (auto* mp = proc.getApvts().getParameter(vtt::plugin::param_ids::kMode))
                mp->setValueNotifyingHost(mp->convertTo0to1(0.0f));
            if (auto* cp = proc.getApvts().getParameter(vtt::plugin::param_ids::kColorOn))
                cp->setValueNotifyingHost(0.0f);
            editor->pumpTelemetryNow();

            editor->setSize(1080, 620);
            const auto open = measure(proc, editor.get());
            std::filesystem::create_directories(outputDir);
            std::ofstream csv(outputDir / "cpu_benchmark_clean.csv");
            csv << "scenario,audio_seconds,dsp_ms,dsp_realtime_pct,offscreen_ms,frames\n";
            auto row = [&](const char* name, const Result& result) {
                csv << name << ",10.0," << std::fixed << std::setprecision(3) << result.dspMs << ","
                    << result.dspMs / 100.0 << "," << result.paintMs << "," << result.frames << "\n";
            };
            row("clean_ui_closed", closed);
            row("clean_ui_offscreen", open);
            check("Identical audio with 300 offscreen frames", open.identical && open.frames == 300,
                  "frames=" + std::to_string(open.frames));
            check("Plugin DSP benchmark (10s stereo @ 48kHz)",
                  csv.good() && closed.dspMs < 1500 && open.dspMs < 2000,
                  "closed_ms=" + std::to_string(closed.dspMs) + ", open_ms=" + std::to_string(open.dspMs));
        }
    }

    std::cout << "\nTotal Plugin/UI Test Failures: " << failures << "\n";
    return (failures == 0) ? 0 : 1;
}

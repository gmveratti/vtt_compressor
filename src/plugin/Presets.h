#pragma once

#include "plugin/Parameters.h"
#include <array>
#include <string>

namespace vtt::plugin
{

struct PresetDefinition
{
    const char* name;
    const char* intent;
    const char* thresholdGuide;

    int mode          = 0; // 0 = Clean, 1 = FET, 2 = Opto
    float thresholdDb = -18.0f;
    float ratio       = 3.0f;
    float kneeDb      = 6.0f;
    float attackMs    = 15.0f;
    float releaseMs   = 120.0f;
    float inputTrim   = 0.0f;
    float outputTrim  = 0.0f;
    float makeupDb    = 0.0f;
    float mixPct      = 100.0f;
    bool scHpfOn      = false;
    float scHpfFreq   = 80.0f;
    bool scLpfOn      = false;
    float scLpfFreq   = 12000.0f;
};

inline constexpr std::array<PresetDefinition, 6> kFactoryPresets = {{
    {
        "Default (Clean)",
        "Ponto de partida neutro para nivelamento geral transparente.",
        "Ajuste o Threshold ate observar 2 a 4 dB de reducao nos picos principais.",
        0, -18.0f, 3.0f, 6.0f, 15.0f, 120.0f, 0.0f, 0.0f, 0.0f, 100.0f, false, 80.0f, false, 12000.0f
    },
    {
        "Vocal Gentle",
        "Controle suave de dinamica vocal preservando respiracoes e articulacao natural.",
        "Abaixe o Threshold ate obter 2 a 3 dB de GR nas frases medias e ate 5 dB nos refroes.",
        0, -20.0f, 2.2f, 10.0f, 18.0f, 140.0f, 0.0f, 0.0f, 1.5f, 100.0f, true, 90.0f, false, 12000.0f
    },
    {
        "Vocal Forward",
        "Presenca consistente para voz principal em mixagens densas com controle rapido de picos.",
        "Ajuste o Threshold para 4 a 7 dB de GR constante nas silabas fortes; compense com Makeup.",
        0, -22.0f, 4.0f, 6.0f, 6.0f, 85.0f, 0.0f, 0.0f, 3.0f, 100.0f, true, 110.0f, false, 12000.0f
    },
    {
        "Drum Punch",
        "Acentua o impacto inicial de caixa e bumbo deixando o transiente passar antes de comprimir.",
        "Posicione o Threshold logo abaixo dos picos de caixa/bumbo para 3 a 6 dB de GR ritmica.",
        0, -16.0f, 4.5f, 3.0f, 28.0f, 75.0f, 0.0f, 0.0f, 2.0f, 85.0f, true, 75.0f, false, 12000.0f
    },
    {
        "Bass Control",
        "Estabiliza notas graves irregulares mantendo peso e definicao no ataque da corda.",
        "Ajuste o Threshold para 3 a 6 dB de GR nas notas mais fortes sem bombear o sustain.",
        0, -19.0f, 4.0f, 5.0f, 12.0f, 110.0f, 0.0f, 0.0f, 2.0f, 100.0f, false, 60.0f, false, 12000.0f
    },
    {
        "Bus Glue",
        "Coesao sutil para subgrupos e mix bus com joelho progressivo e filtro de graves no detector.",
        "Ajuste o Threshold para 1 a 2,5 dB de GR nos trechos mais cheios sem achatar transientes.",
        0, -14.0f, 2.0f, 8.0f, 30.0f, 160.0f, 0.0f, 0.0f, 1.0f, 100.0f, true, 100.0f, false, 12000.0f
    }
}};

inline void applyPresetToApvts(juce::AudioProcessorValueTreeState& apvts, const PresetDefinition& preset)
{
    auto setVal = [&](const char* id, float plainValue) {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(plainValue));
    };

    setVal(param_ids::kMode, static_cast<float>(preset.mode));
    setVal(param_ids::kThreshold, preset.thresholdDb);
    setVal(param_ids::kRatio, preset.ratio);
    setVal(param_ids::kKnee, preset.kneeDb);
    setVal(param_ids::kAttack, preset.attackMs);
    setVal(param_ids::kRelease, preset.releaseMs);
    setVal(param_ids::kInputTrim, preset.inputTrim);
    setVal(param_ids::kOutputTrim, preset.outputTrim);
    setVal(param_ids::kMakeup, preset.makeupDb);
    setVal(param_ids::kMix, preset.mixPct);
    setVal(param_ids::kScSource, 0.0f);
    setVal(param_ids::kScHpfOn, preset.scHpfOn ? 1.0f : 0.0f);
    setVal(param_ids::kScHpfFreq, preset.scHpfFreq);
    setVal(param_ids::kScLpfOn, preset.scLpfOn ? 1.0f : 0.0f);
    setVal(param_ids::kScLpfFreq, preset.scLpfFreq);
    setVal(param_ids::kScListen, 0.0f);
    setVal(param_ids::kColorOn, 0.0f);
    setVal(param_ids::kBypass, 0.0f);
}

} // namespace vtt::plugin

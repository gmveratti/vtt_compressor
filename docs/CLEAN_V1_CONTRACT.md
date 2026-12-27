# Contrato Comum de Compressão — `vtt::clean_v1`

Este documento especifica o núcleo isolado `vtt::clean_v1` (`src/dsp/CleanV1.h`, `src/dsp/CleanV1.cpp`), projetado sem dependências de JUCE ou de host para reaproveitamento direto em outros produtos da VTT Audio (como o **VOX**).

## 1. Interface C++20

```cpp
namespace vtt::clean_v1
{
    struct Params
    {
        float thresholdDb = -18.0f; // [-60, 0] dBFS
        float ratio       = 3.0f;   // [1, 20] (:1)
        float kneeDb      = 6.0f;   // [0, 24] dB
        float attackMs    = 15.0f;  // [0.1, 200] ms (estritamente > 0)
        float releaseMs   = 120.0f; // [10, 2000] ms (estritamente > 0)
    };

    class Compressor
    {
    public:
        void prepare(double sampleRate, int maxBlock, int channels) noexcept;
        void reset() noexcept;
        void process(float* const* audio, int numSamples, const Params& params) noexcept;

        // Passo unitário para wrappers com sidechain/filtragem sem alterar o contrato:
        double stepGainReductionDb(double detectorPeakLinear, const Params& params) noexcept;
    };
}
```

## 2. Lei Matemática

Para cada amostra $n$:
1. **Detecção estéreo vinculada**: $p = \max_c |x_c[n]|$.
2. **Nível em dBFS**: $L = 20 \log_{10}(\max(p, 10^{-9}))$.
3. **Excesso e inclinação**: $x = L - T$, $s = 1 - 1/R$, $k = \text{kneeDb}$.
4. **Redução alvo estática** ($\text{GR}_{\text{alvo}} \ge 0$):
   - Se $k = 0$: $\text{GR}_{\text{alvo}} = s \cdot \max(0, x)$.
   - Se $k > 0$:
     - $0$ para $x \le -k/2$;
     - $s \cdot \frac{(x + k/2)^2}{2k}$ para $-k/2 < x < k/2$;
     - $s \cdot x$ para $x \ge k/2$.
5. **Suavização exponencial em dB** (iniciada em $0$):
   - $a = \exp\left(\frac{-1}{0.001 \cdot \text{tempoMs} \cdot f_s}\right)$, escolhendo `attackMs` quando $\text{GR}_{\text{alvo}} > \text{GR}_{n-1}$ e `releaseMs` no restante.
   - $\text{GR}_n = a \cdot \text{GR}_{n-1} + (1 - a) \cdot \text{GR}_{\text{alvo}}$.
6. **Aplicação de ganho**: $g = 10^{-\text{GR}_n / 20}$ aplicado igualmente a todos os canais, preservando a imagem estéreo.

## 3. Responsabilidades do Wrapper

- **Suavização de parâmetros** (threshold, ratio, knee, attack, release, trims, makeup, mix, bypass) fica no wrapper (`VttCompEngine`).
- **Sidechain** interno/externo, HPF/LPF do detector, audição, makeup, compressão paralela e estágio Color ficam no wrapper, reutilizando `stepGainReductionDb(...)` para preservar a mesma lei exata sem duplicação.
- **Latência**: o núcleo `vtt::clean_v1` possui **0 amostras** de latência e nenhuma alocação em tempo real.

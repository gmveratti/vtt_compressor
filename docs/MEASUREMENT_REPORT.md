# VTT COMP — Relatório de Medições e Validação

## Revisão de regressão do motor

A suíte C++20 foi executada em Linux com GCC 14 e otimização O3. Os três novos testes falharam no motor original 7dba253 e passaram na revisão, totalizando 22/22 testes de DSP e bancada. A tabela compara as mesmas entradas a 48 kHz.

| Ensaio | Original | Revisão |
|---|---:|---:|
| Maior redução após 10 s de silêncio em outro modo e 10 ms de sinal fraco ao retornar | 11,56 dB | 0,00 dB |
| Pico ao reativar Color em silêncio | −26,92 dBFS | zero digital |
| Impulso no Audition interno | amostra 0 | amostra 22 |

O teste de Audition inclui chave externa mono, saída estéreo e blocos de oito amostras. Ao voltar para um modo já inaudível, o motor começa com estado limpo. Se a troca interromper uma transição, os motores ainda audíveis mantêm o estado. O Color descarta o histórico dos filtros ao terminar a transição de desligamento.

O CSV de ataque FET foi regenerado no Linux. Para o seno, a bancada calcula o pico da redução em 50 ms e mede os primeiros cruzamentos de 10%, 63,212% e 90% em uma segunda passagem após reset. Os demais CSVs históricos são da primeira execução Windows x64 com MSVC 19.44.

## 1. Motor Clean v1 (`vtt::clean_v1`)

- **Teste de referência obrigatório (48 kHz, TH −18 dBFS, Ratio 4:1, Knee 0 dB, Attack 10 ms, Release 100 ms)**:
  - Blocos testados: `1, 64, 257, 1024` e tamanhos variáveis.
  - Pontos esperados: `5,689 dB` (480 amostras), `9,000 dB` (48.000 amostras), `3,311 dB` (52.800 amostras). Tolerância: `±0,02 dB`.
  - **Resultado**: **APROVADO** — erro máximo contra referência matemática independente: **`0,000001 dB`**. CSV: `measurements/clean_v1_reference_48k.csv`.
- **Curva estática em 121 níveis (−60 a 0 dBFS, passo 0,5 dB) para Knee 0, 6 e 24 dB**:
  - **Resultado**: **APROVADO** — erro máximo em regime permanente: **`0,000001 dB`** (limite: `0,05 dB`). CSV: `measurements/clean_v1_static_curve_121pts.csv`.
- **Continuidade C0/C1 nas bordas do knee**: salto máximo de valor `7,5e-5 dB`, salto máximo de inclinação `6,25e-6`. **APROVADO**.
- **Ganho unitário (Ratio 1:1 após reset)**: diferença absoluta máxima `0,000000`. **APROVADO**.
- **Preservação de imagem estéreo (pico apenas no canal L)**: `gainL = -9,000000 dB`, `gainR = -9,000000 dB`. **APROVADO**.
- **Wrapper Clean**:
  - `Mix 0%` com trims neutros: diferença máxima `0,000000` (alinhado à latência constante de 22 amostras).
  - **Sidechain externo conectado e silencioso**: `usingExt = 1`, `grDb = 0,000000 dB` (nunca substitui pelo sinal interno).
  - **Sidechain externo com pulso (−6 dBFS)**: `grDb = 16,20 dB` (esperado `~16,2 dB`).
  - **Filtros HPF/LPF do detector**: zero coloração direta na saída principal (`maxAbsDiff = 0,000000` com Ratio 1:1).
  - **Estabilidade mono/estéreo em 44,1 / 48 / 96 kHz** com blocos `1, 64, 257, 1024`, silêncio, impulsos, rajadas e automação extrema: todas as amostras finitas. **APROVADO**.

## 2. Motor FET (Realimentação Implícita Estabilizada + Punch)

- **Topologia**: detector interno por realimentação implícita monotônica a partir da saída comprimida anterior (antes de makeup, Color e mix), com oversampling interno `4×` no laço de controle. Em sidechain externo, alterna automaticamente para feed-forward com curva estática equivalente `(1 − 1/R) · max(0, L_ext − T)`.
- **Estabilidade extrema (20:1, ataque nominal 20 µs, degrau para 0 dBFS @ 44,1 kHz)**:
  - **Resultado**: **APROVADO** — estritamente monotônico (zero oscilação), regime permanente `17,100000 dB` (alvo exato `17,10 dB`).
- **Ataque efetivo em malha fechada (4:1, degrau constante vs seno 1 kHz)** — CSV: `measurements/fet_closed_loop_attack.csv`:

| Sample Rate | Período (1 amostra) | Estímulo | Nominal (µs) | t63% (µs) | t10–90% (µs) | GR Regime (dB) |
|---:|---:|---|---:|---:|---:|---:|
| 44,1 kHz | 22,68 µs | Degrau const. | 20 | 22,68 | 22,68 | 9,00 |
| 44,1 kHz | 22,68 µs | Degrau const. | 100 | 45,35 | 68,03 | 9,00 |
| 44,1 kHz | 22,68 µs | Degrau const. | 800 | 226,76 | 430,84 | 9,00 |
| 44,1 kHz | 22,68 µs | Seno 1 kHz | 20 | 136,05 | 113,38 | 8,99 |
| 48,0 kHz | 20,83 µs | Degrau const. | 20 | 20,83 | 20,83 | 9,00 |
| 48,0 kHz | 20,83 µs | Degrau const. | 800 | 229,17 | 437,50 | 9,00 |
| 96,0 kHz | 10,42 µs | Degrau const. | 20 | 20,83 | 10,42 | 9,00 |

  *Nota de limite de medição*: Na taxa de saída externa, a resolução temporal de observação é limitada ao período de 1 amostra (`22,68 µs` em 44,1 kHz). Pela realimentação negativa com `R = 4`, a constante efetiva em malha fechada acelera por fator `~R` em relação à constante nominal de malha aberta (ex.: `800 µs -> ~227 µs` em t63%), e em sinal senoidal de 1 kHz o tempo até t63% inclui o tempo de subida da própria onda senoidal (quarto de período = `250 µs`).

- **Punch em bumbo (55 Hz) e caixa (220 Hz + 4,2 kHz)** — CSV: `measurements/fet_punch_drums.csv`:
  - Bumbo: `8,00 dB` (Punch OFF) → `0,00 dB` (Punch ON) — evita bombeamento pelos graves.
  - Caixa: `8,34 dB` (Punch OFF) → `8,25 dB` (Punch ON) — mantém controle nos transientes médio-agudos.

## 3. Motor Opto (Memória de Exposição Bi-Exponencial)

- **Protótipo analítico**: `g(60 ms) = 0,500000`, cauda a 1% em `555 ms` para `T = 130 ms` e `1907 ms` para `T = 500 ms`. **APROVADO**.
- **Pulsos de 100 ms, 1 s e 5 s (GR inicial idêntica de 16,714 dB, Time = 1,0×)** — CSV: `measurements/opto_exposure_recovery.csv`:

| Duração do Pulso | GR Inicial (dB) | `T` Travado (ms) | Meia Recuperação (50%) | Cauda a 1% |
|---:|---:|---:|---:|---:|
| 100 ms | 16,714 | 211,7 | 60,02 ms | 851,6 ms |
| 1.000 ms | 16,714 | 868,9 | 60,02 ms | 3.257,5 ms |
| 5.000 ms | 16,714 | 1.350,0 | 60,00 ms | 5.020,0 ms |

- **Pausas curtas entre sílabas** (5 rajadas de 200 ms com pausas de 80 ms): salto máximo por amostra `0,029 dB`, estados contínuos sem reinício de cauda. CSV: `measurements/opto_syllables.csv`.
- **Faixas dos controles**: `Amount` (`0–100%`) desloca o limiar efetivo de `-6` a `-42 dBFS` com joelho largo de `18 dB`; `Time` (`0,25×–4,00×`) escala as constantes rápida (`35 ms`) e lenta (`T`) de recuperação.

## 4. Estágio Color e Oversampling

- **Calibração interna**: referência em seno de pico `-18 dBFS`, normalização analítica em pequeno sinal (`f'(0) = 1,0`). Erro medido a `-60 dBFS`: **`0,0046 dB`**; DC residual em modo Assimétrico: **`0,000001`**.
- **Harmônicos H2–H7 @ 1 kHz** — CSV: `measurements/color_harmonics_1khz.csv`:

| Configuração | Entrada | H1 (dB) | H2 (dB) | H3 (dB) | H4 (dB) | H5 (dB) | H6 (dB) | H7 (dB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Color OFF | −18 dBFS | −18,00 | −177,33 | −195,37 | −226,62 | −211,98 | −218,36 | −236,92 |
| Symmetric (75%) | −18 dBFS | −18,38 | −177,61 | −55,09 | −216,78 | −90,15 | −218,84 | −125,09 |
| Asymmetric (75%) | −18 dBFS | −18,30 | −43,43 | −57,08 | −74,99 | −96,02 | −108,38 | −139,91 |
| Symmetric (75%) | −6 dBFS | −10,10 | −168,39 | −27,08 | −185,32 | −41,67 | −200,65 | −56,03 |
| Asymmetric (75%) | −6 dBFS | −9,58 | −29,01 | −27,40 | −39,25 | −43,49 | −51,14 | −60,26 |

- **IMD Dois Tons (1.000 Hz + 1.200 Hz @ −12 dBFS)** — CSV: `measurements/color_imd_twotone.csv`:
  - `color_off`: IMD2 (200 Hz) = `-169,21 dB`, IMD3 (800/1400 Hz) = `-131,39 dB`.
  - `sym_drive75`: IMD2 = `-81,19 dB`, IMD3 = `-34,26 dB`.
  - `asym_drive75`: IMD2 = `-32,46 dB`, IMD3 = `-34,78 dB`.
- **Comparação Offline 1× vs 2× vs 4× (Seno 9.973 Hz @ −6 dBFS, Drive 80%)** — CSV: `measurements/color_oversampling_comparison.csv`:

| Fator OS | Latência (amostras) | Delay Impulso Medido | Alias 3f (18,08 kHz) | Alias 5f (1,86 kHz) | CPU (10s estéreo) |
|---:|---:|---:|---:|---:|---:|
| 1× | 0 | 0 | −26,75 dB | −40,46 dB | 52,5 ms |
| 2× | 14 | 14 | −73,91 dB | −109,95 dB | 180,1 ms |
| 4× | 22 | 22 | −73,46 dB | −105,17 dB | 388,2 ms |

- **Escolha de produção**: **4× FIR Kaiser 31 taps** com compensação fixa de `22 amostras` (`0,46 ms` a 48 kHz) aplicada nos caminhos seco, paralelo e bypass, garantindo troca de modo e bypass de Color sem estalos (`maxSampleJump = 0,014`) e latência constante reportada ao host.

## 5. Interface, CPU e Itens para Audição em DAW

- A execução anterior de sete testes JUCE foi feita antes da revisão. A suíte de interface atual aguarda nova execução no Windows.
- O CSV histórico de CPU da revisão inicial reutilizava a saída como entrada e não incluía a renderização. Desconsidere seus tempos. Para substituí-lo, execute novamente vtt_plugin_tests com --output-dir measurements.
- O benchmark revisado usa os mesmos 480.000 pares de amostras em ambas as passagens, aquecimento equivalente e blocos de 256. Ele compara cada amostra de saída e mede separadamente o tempo de processBlock e o de 300 renderizações completas fora da tela em 1080×620. A porcentagem indica tempo de DSP dividido por dez segundos de áudio. Não mede a ocupação global da CPU em uma DAW.
- **`pluginval`**: não encontrado instalado no ambiente Windows atual (não executado; nunca reportado como aprovado).
- **Pendente de audição subjetiva em DAW**:
  - Comparação musical em volume igualado (A/B) de **voz, baixo e bateria** reais nos modos Clean, FET (com/sem Punch), Opto (Compress/Limit) e Color (Sym/Asym).
  - Verificação de roteamento de bus externo de sidechain em DAWs específicas (Reaper, Cubase, Ableton Live, Studio One).

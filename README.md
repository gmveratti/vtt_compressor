# VTT COMP — VTT Audio

Compressor gráfico profissional da **VTT Audio** (`Vtta` / `Vcmp`) com três motores independentes (**Clean v1**, **FET** e **Opto**), estágio **Color** com oversampling 4×, sidechain interno/externo com filtragem exclusiva do detector e interface gráfica de leitura direta em tempo real.

## Arquitetura

- **Núcleo isolado `vtt::clean_v1`** (`src/dsp/CleanV1.h`, `src/dsp/CleanV1.cpp`): C++20 puro, sem dependência de JUCE, pronto para reaproveitamento no VOX. Veja [CLEAN_V1_CONTRACT.md](docs/CLEAN_V1_CONTRACT.md).
- **Motores obrigatórios**:
  - `Clean`: lei feed-forward com joelho quadrático suave (0–24 dB), threshold −60..0 dBFS, ratio 1:1..20:1, attack 0,1..200 ms, release 10..2000 ms.
  - `FET` (`src/dsp/FetCompressor.*`): realimentação implícita monotônica estabilizada com oversampling interno 4× (ataque 20–800 µs, release 50–1100 ms, ratios 4/8/12/20:1, Input/Output independentes e filtro Punch no detector). Em sidechain externo usa feed-forward equivalente.
  - `Opto` (`src/dsp/OptoCompressor.*`): memória de exposição bi-exponencial contínua (`g(60 ms) = 0,5`, cauda dependente de duração/intensidade), ataque nominal 10 ms, controles `Amount`, `Time` e `Limit`.
  - `Color` (`src/dsp/ColorStage.*`): estágio harmônico independente com bypass real, `Drive`, `Trim`, topologias `Symmetric` e `Asymmetric` (compensada em DC e normalizada em pequeno sinal a −18 dBFS), oversampling linear-phase FIR Kaiser 31 taps (4×) com compensação fixa de atraso (22 amostras) em seco, paralelo e bypass.
- **Interface gráfica** (`src/ui/`, `src/plugin/PluginEditor.*`): janela 1080×620 redimensionável (mín. 860×520), paleta grafite fosco, cobre para GR, marfim para texto/saída e azul acinzentado para entrada. Curva estática interativa (arraste threshold/ratio, scroll para knee, Shift para precisão, duplo clique para reset), histórico sincronizado (2/5/10 s + Freeze), medidores com retenção de pico, painel expansível de sidechain, presets e A/B.

## Compilação Reproduzível (Windows x64)

Pré-requisitos: **CMake ≥ 3.22**, **Visual Studio 2022 (MSVC C++20)** e acesso ao Git na primeira configuração para baixar o **JUCE 8.0.8** fixado via `FetchContent`.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DVTT_BUILD_PLUGIN=ON -DVTT_BUILD_TESTS=ON
cmake --build build --config Release --target VTTComp_VST3 VTTComp_Standalone vtt_dsp_tests vtt_plugin_tests -- /m
```

### Binários Gerados
- **VST3**: `build/VTTComp_artefacts/Release/VST3/VTT COMP.vst3`
- **Standalone**: `build/VTTComp_artefacts/Release/Standalone/VTT COMP.exe`

### Executar Testes e Bancada de Medição

```powershell
.\build\Release\vtt_dsp_tests.exe --output-dir .\measurements
.\build\vtt_plugin_tests_artefacts\Release\vtt_plugin_tests.exe --screenshots-dir .\screenshots --output-dir .\measurements
```

## Documentação e Artefatos
- [Contrato Clean v1](docs/CLEAN_V1_CONTRACT.md)
- [Presets de Fábrica e Guia de Threshold](docs/PRESETS.md)
- [Relatório de Medições e Validação](docs/MEASUREMENT_REPORT.md)
- CSVs numéricos em `measurements/`
- Capturas visuais (1080×620 e 860×520) em `screenshots/`

## Dependências e Licenças
- **JUCE 8.0.8** (`https://github.com/juce-framework/JUCE.git`, tag `8.0.8`) — licença AGPLv3 / Comercial JUCE.
- Nenhum código-fonte de projetos GPL terceiros (`faustCompressors`, `SimpleCompressor`) foi incorporado; toda a implementação DSP é independente.

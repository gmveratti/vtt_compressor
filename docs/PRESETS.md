# Presets de Fábrica — VTT COMP

Todos os presets de fábrica operam no motor **Clean** como pontos de partida transparentes e previsíveis. Nenhum preset simula hardware específico.

| Preset | Threshold | Ratio | Knee | Attack | Release | Makeup | Mix | SC HPF | Intenção | Como acertar o Threshold |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| **Default (Clean)** | −18,0 dB | 3,0:1 | 6,0 dB | 15,0 ms | 120 ms | 0,0 dB | 100% | Off | Ponto de partida neutro para nivelamento geral transparente. | Ajuste o Threshold até observar **2 a 4 dB** de redução nos picos principais. |
| **Vocal Gentle** | −20,0 dB | 2,2:1 | 10,0 dB | 18,0 ms | 140 ms | +1,5 dB | 100% | 90 Hz | Controle suave de dinâmica vocal preservando respirações e articulação natural. | Abaixe o Threshold até obter **2 a 3 dB** de GR nas frases médias e até **5 dB** nos refrões. |
| **Vocal Forward** | −22,0 dB | 4,0:1 | 6,0 dB | 6,0 ms | 85 ms | +3,0 dB | 100% | 110 Hz | Presença consistente para voz principal em mixagens densas com controle rápido de picos. | Ajuste o Threshold para **4 a 7 dB** de GR constante nas sílabas fortes; ajuste Makeup para igualar o volume percebido. |
| **Drum Punch** | −16,0 dB | 4,5:1 | 3,0 dB | 28,0 ms | 75 ms | +2,0 dB | 85% | 75 Hz | Acentua o impacto inicial de caixa e bumbo deixando o transiente passar antes de comprimir. | Posicione o Threshold logo abaixo dos picos de caixa/bumbo para **3 a 6 dB** de GR rítmica sincronizada ao andamento. |
| **Bass Control** | −19,0 dB | 4,0:1 | 5,0 dB | 12,0 ms | 110 ms | +2,0 dB | 100% | Off | Estabiliza notas graves irregulares mantendo peso e definição no ataque da corda. | Ajuste o Threshold para **3 a 6 dB** de GR nas notas mais fortes sem bombear o sustain. |
| **Bus Glue** | −14,0 dB | 2,0:1 | 8,0 dB | 30,0 ms | 160 ms | +1,0 dB | 100% | 100 Hz | Coesão sutil para subgrupos e mix bus com joelho progressivo e filtro de graves no detector. | Ajuste o Threshold para **1 a 2,5 dB** de GR nos trechos mais cheios sem achatar transientes. |

## Dica de calibração rápida
Use a **curva de transferência** à esquerda para visualizar o marcador azul (nível detectado) em relação ao ponto de Threshold, e o **histórico sincronizado** à direita (escala em cobre) para conferir se o release retorna próximo de 0 dB entre os transientes.

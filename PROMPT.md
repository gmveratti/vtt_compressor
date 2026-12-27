# VTT COMP | Neon médio

Construa o VTT COMP, compressor gráfico profissional da VTT Audio. Trabalhe na raiz de gmveratti/vtt_compressor, código Vcmp. Quero ver e editar diretamente a relação entre o nível de entrada e o de saída e entender o que o compressor faz em cada instante. Inspire-se na facilidade de leitura do FabFilter Pro-C, com identidade, composição, ícones e implementação originais.

## 1. Motor e controles

Comece pelo Clean v1 especificado abaixo. Mantenha-o isolado para reaproveitamento no VOX. Faça o primeiro build processar áudio de verdade antes de polir a interface. Ofereça threshold de −60 a 0 dBFS, ratio de 1:1 a 20:1, knee de 0 a 24 dB, ataque de 0,1 a 200 ms, release de 10 a 2.000 ms, trim de entrada e saída ±24 dB, makeup ±18 dB e mix de 0 a 100%. Padrão inicial de −18 dBFS, 3:1, 6 dB, 15 ms, 120 ms e mix 100%. Trims e makeup neutros.

Depois adicione sidechain interno e externo opcional, com HPF e LPF ajustáveis apenas no detector, escuta do detector e indicação clara da fonte efetiva. Se o host não oferecer o bus externo, sinalize e permita usar o interno. Não substitua uma entrada externa conectada e silenciosa pelo sinal interno. Separe o cálculo da redução e a aplicação do ganho para reutilizar a mesma lei do Clean sem alterar seu contrato. Preserve a imagem estéreo. Implemente compressão paralela com crossfade linear entre sinais alinhados. Mantenha o modo padrão sem lookahead e sem latência adicional.

## 2. A interface é parte do instrumento

Desenhe uma janela inicial de aproximadamente 1080 × 620, redimensionável. Use grafite fosco, cobre para redução de ganho, marfim para textos e azul acinzentado para entrada. Tipografia clara, contraste alto, um único símbolo V. Evite painéis genéricos de dashboard. Reserve a maior parte da tela aos gráficos.

- À esquerda, curva estática em escala de −60 a 0 dBFS nos dois eixos, diagonal 1:1, região do knee e marcador do nível detectado. Derive a curva da função real do DSP. Diferencie visualmente a resposta estática da redução instantânea suavizada.
- Arrastar o ponto de threshold altera o limiar. Arrastar a alça acima dele altera a inclinação e o ratio. Scroll sobre o ponto ajusta knee. Implemente Shift para precisão, duplo clique para reset, valor numérico editável, limites e gestos de automação do host. Evite divisões por zero perto dos extremos.
- À direita, histórico sincronizado da entrada, saída e redução de ganho real, com janelas de 2, 5 e 10 segundos. Registre máximos por intervalo para preservar transientes. Mostre GR em escala própria e medidores com retenção de pico. Congelar o gráfico deve manter o áudio em funcionamento.
- Abaixo, knobs de ataque, release, threshold, ratio, knee, makeup e mix. Sidechain em painel expansível. No topo, presets, A/B, copiar A para B e bypass. Todas as formas de edição devem atualizar a mesma fonte de parâmetros.

## 3. Validação e acabamento

Inclua presets Vocal Gentle, Vocal Forward, Drum Punch, Bass Control e Bus Glue. Documente a intenção e como acertar o threshold para o nível da faixa. Não rotule presets como emulações analógicas. Termine o modo Clean por inteiro antes de implementar os demais modos obrigatórios.

Além dos testes comuns, verifique a curva em pelo menos 121 níveis de entrada para knee de 0, 6 e 24 dB, com erro máximo de 0,05 dB em regime permanente. Teste continuidade nas bordas do knee, ataque e release, mix 0% com trims neutros, sidechain externo com pulsos e com silêncio, estéreo com pico em apenas um canal e filtro do detector sem coloração direta na saída. Teste ida e volta entre dB e pixels, gestos nas extremidades e consistência entre gráfico e DSP. Registre resultados numéricos. Avalie consumo de CPU com interface aberta e fechada se o ambiente permitir.

## 4. Três motores obrigatórios e uma bancada de medição

A fase Clean é a referência. Depois de validá-la, prossiga na mesma tarefa até implementar FET e Opto de verdade. Separe detector, cálculo de ganho, memória temporal, estágio de cor e roteamento. Uma troca de nome, preset de tempos ou saturador depois do Clean é insuficiente. Os nomes comerciais abaixo são referências técnicas. Não use logos nem prometa reprodução exata de circuitos sem medições de bancada.

### FET | Picos e ataque

- Para o detector interno, experimente realimentação a partir da saída comprimida anterior, antes de makeup, saturação e mix. Não reutilize a inclinação feed-forward nessa malha. Em dB, para joelho duro, use alvo (R − 1) × max(0, nível de saída − limiar) como referência de regime. Resolva ou estabilize a malha, por exemplo com atualização implícita monotônica de custo limitado. Uma recorrência explícita com ratio alto e ataque curto pode oscilar. Verifique estabilidade no limite. Para chave externa use detecção feed-forward com curva equivalente e documente a mudança.
- Disponibilize relações 4, 8, 12 e 20, ataque nominal 20–800 µs e release 50–1.100 ms. Use parâmetros próprios para o modo, sem limitar o ataque ao mínimo do Clean. Ofereça Input para empurrar o sinal contra o limiar e Output independente. Adicione Punch opcional com corte de graves e ênfase suave nos agudos somente no detector. Teste com bumbo e caixa.
- Meça o ataque efetivo do sistema fechado. A 44,1 kHz uma amostra dura 22,68 µs. Use resolução interna suficiente para o extremo rápido, avalie oversampling na malha completa e divulgue o limite da medição. Não equipare a constante de um filtro isolado ao tempo de resposta do hardware.

### Opto | Nivelamento musical

- Modele uma memória da exposição à redução de ganho. Use joelho largo, curva progressiva e ataque nominal de 10 ms. A recuperação deve depender da intensidade e duração anteriores. Inclua controles Amount e Time, documentando a faixa de alteração. O gráfico deve mostrar a curva nominal e o comportamento medido separadamente.
- Protótipo para recuperação livre após retirar o estímulo, no ajuste nominal. Modele a fração de redução restante em dB como g(t) = w exp(−t/35) + (1−w) exp(−t/T), t em ms. No início da soltura fixe T entre 130 e 1.350 ms conforme memória lenta da GR. Use w = (exp(−60/T) − 0,5)/(exp(−60/T) − exp(−60/35)). Assim g(60) vale 0,5. Para T = 130 e 500 ms a fração cai abaixo de 1% em aproximadamente 555 e 1.907 ms. Esse critério de 1% é uma convenção nossa. Mantenha estados contínuos ao retomar ataque ou mudar alvo. Não reinicie a cauda a cada amostra.
- Teste pulsos de 100 ms, 1 s e 5 s com redução inicial comparável. Compare tempo de meia recuperação e cauda a 1%. A exposição mais longa deve prolongar a cauda. Faça também testes com pausas curtas entre sílabas.

### Cor e validação

- Crie estágio Color independente com bypass real, Drive e Trim. Compare saturação simétrica e assimétrica compensada em DC, normalizada em pequeno sinal. Calibre internamente, por exemplo com seno de pico −18 dBFS, e documente. Não atribua o resultado a válvula ou transformador específicos. Compare 1×, 2× e 4× em render offline e escolha por aliasing, CPU e latência. Compense atrasos em seco, paralelo e bypass. Troque modo sem estalos e sem mudar latência silenciosamente.
- Exporte curvas entrada/saída, redução versus tempo, harmônicos H2–H7 em 1 kHz, distorção por intermodulação em dois tons e aliasing com seno alto. Separe medições com Color ligado e desligado. Use degraus em amplitude constante para tempos do detector e repita com áudio senoidal. Declare se mediu 63%, 10–90% ou recuperação a 50%. As tolerâncias da curva Clean aplicam-se só a ele. Em FET e Opto, relate discrepâncias em relação aos alvos. Inclua comparação de voz, baixo e bateria a volume equivalente quando houver material autorizado.
- Caso implemente lookahead depois dos três modos, trate a trajetória de ganho antecipada, alinhe caminhos e reporte latência. Não anuncie brickwall sem testes de overshoot.

### Referências comentadas

- [Softube FET Mk II](https://cdn.softube.com/uk/user-manuals/fet-compressor-mk-ii) orienta filtragem do detector, Punch, estéreo e paralelo. [Softube Opto](https://cdn.softube.com/uk/user-manuals/opto-compressor) orienta interação de nível, tempo e cor.
- [1176LN](https://help.uaudio.com/hc/en-us/articles/206007816-1176LN-Classic-Limiting-Amplifier) e [LA-2A](https://help.uaudio.com/hc/en-us/articles/206356233-Teletronix-LA-2A-Classic-Leveling-Amplifier) fornecem faixas nominais de hardware. O modelo matemático acima é uma proposta VTT.
- [faustCompressors](https://github.com/magnetophon/faustCompressors) permite comparar topologias, detectores e posição da suavização. [SimpleCompressor](https://github.com/DanielRudrich/SimpleCompressor) separa cálculo de ganho e antecipação. Ambos são GPL-3.0. Estude os conceitos e escreva implementação independente, sem incorporar fontes desses projetos. Registre versões e licenças das dependências efetivamente usadas.

## Como executar e validar

Trabalhe como engenheiro de áudio e desenvolvedor de produto. Implemente, compile, teste e corrija em ciclos até entregar uma versão utilizável. Não pare na proposta, no layout ou no primeiro build. Leia AGENTS.md, confira o estado do Git e as convenções locais. Preserve alterações existentes. Use uma área de trabalho isolada para este produto. Em monorepo, mantenha as alterações dentro do diretório indicado, com CMake próprio configurável diretamente. Em repositório exclusivo, use a raiz. Não edite o VTTRIG, o outro plugin ou arquivos compartilhados fora do escopo. Não publique, faça merge ou instale no sistema.

Priorize Windows x64, VST3 e Standalone. Em projeto novo, use C++20, CMake e JUCE com versão fixa, respeitando licenças. Reaproveite a infraestrutura compatível existente. Separe o motor C++ da interface e do host. Dê ao plugin identificadores próprios, fabricante VTT Audio, código Vtta. Garanta automação com IDs estáveis, gestos de edição, estado versionado, restauração de presets e múltiplas instâncias independentes. Não dependa de rede durante o uso.

No callback de áudio, evite alocação, locks, I/O e chamadas à interface. Pré-aloque memória, suavize alterações, trate denormais e mudanças de sample rate. Transfira telemetria sem bloquear e descarte dados visuais em excesso. A janela fechada não pode alterar o áudio. Exiba somente medições reais. Teste mono e estéreo em 44,1, 48 e 96 kHz com blocos de 1, 64, 257 e 1024 amostras, inclusive tamanhos variáveis. Use silêncio, impulsos, senos, rajadas e automação extrema. Verifique valores finitos, estabilidade, reset, bypass, persistência e independência entre instâncias.

## Contrato comum de compressão Clean v1

Implemente localmente em namespace vtt::clean_v1, separado dos wrappers. Se já existir uma implementação compatível, reutilize-a. Exponha prepare(sampleRate, maxBlock, channels), reset() e process(float* const* audio, int numSamples, const Params& params) in-place, com Params contendo floats thresholdDb, ratio, kneeDb, attackMs, releaseMs. O núcleo usa apenas sinal interno, sem makeup, mix ou lookahead. A suavização dos parâmetros fica no wrapper. Documente o contrato para integração futura. Não espere a outra tarefa.

Para cada amostra, use o maior valor absoluto entre canais. Defina x = 20 log10(max(pico, 1e-9)) − thresholdDb, s = 1 − 1/ratio e k = kneeDb. Com k = 0, a redução alvo é s × max(0, x). Para k > 0, use zero abaixo de −k/2, s × (x + k/2)² / (2k) dentro do joelho e s × x acima de k/2. Suavize a redução positiva em dB, iniciada em zero, com a = exp(−1 / (0,001 × tempoMs × sampleRate)) e GR = a × GR_anterior + (1 − a) × alvo. Use ataque quando o alvo crescer acima da GR anterior, release no restante. Aplique 10^(−GR/20) igualmente aos canais. Tempos estritamente positivos.

Teste de referência obrigatório no núcleo a 48 kHz, threshold −18 dBFS, ratio 4, knee 0, ataque 10 ms e release 100 ms. Gere 48.000 amostras constantes a −6 dBFS seguidas de 48.000 a −30 dBFS. Após 480 amostras, espere 5,689 dB de redução. No fim do primeiro segundo, 9 dB. Após as primeiras 4.800 amostras da segunda parte, 3,311 dB. Tolerância de 0,02 dB. Repita com blocos diferentes e exporte CSV dos pontos medidos. Garanta ganho unitário com ratio 1 após reset. Compare a saída com uma referência matemática independente.

## Critério de entrega

A cada etapa, rode os testes disponíveis, investigue erros e repita. Mantenha um registro curto do progresso e retome do último ponto verificado se houver interrupção. Se faltar SDK ou ambiente gráfico, prossiga com testes isolados do motor e demais verificações possíveis. Execute pluginval se disponível. Inspecione capturas reais nos tamanhos mínimo e padrão, corrigindo cortes e sobreposições. Nunca apresente testes não executados como aprovados.

Entregue código, testes automatizados, CSV, presets, instruções reproduzíveis de compilação e uso, binários e capturas quando gerados. Informe caminhos, comandos executados, resultados, falhas e o que ainda precisa de audição em DAW. Priorize concluir funções essenciais antes de extras. Não deixe controles decorativos ou falsas simulações.

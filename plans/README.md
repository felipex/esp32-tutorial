# Plano de Aprendizagem — ESP-IDF v6.x (ESP32 Genérico)

> **Critério de conclusão (para cada lab e projeto final):**
> - Especificação aprovada em `plans/TASK-Lab XX.md` (projetos: `plans/TASK-Projeto X.Y.md`) antes de implementar
> - Código compilável no ESP-IDF v6.x (`idf.py set-target esp32 && idf.py build`)
> - `sdkconfig.defaults` (e `partitions.csv`, quando aplicável)
> - **`README.md` próprio dentro da pasta do exemplo** (objetivo, esquema de pinagem da placa, build, arquitetura/memória, configs e notas multiplataforma)

## Fluxo de cada Lab
1. Escolher o Lab XX neste roteiro.
2. Escrever a especificação em `plans/TASK-Lab XX.md` e **aguardar aprovação**.
3. Só após o "ok", construir `labs/lab_XX_<slug>/` com código, `README.md` detalhado e esquema de pinagem.
4. Validar o build e então marcar o checkbox e atualizar "Progresso".

Guia de acompanhamento prático para dominar o desenvolvimento profissional com **ESP-IDF v6.x** em C padrão.

## Progresso
- **Módulo 1:**
  - [x] Lab 01 — concluído (spec aprovada, código + `README.md`, build validado em `esp32` em 2026-12-23; revisão 1 com reset reason, app desc, partições, heap por capacidade, stack watermark e `idf.py size`, build validado em 2026-12-23)
  - [x] Lab 02 — concluído (spec aprovada, componentes `led_driver`/`heartbeat` + `README.md`, build validado em `esp32` em 2026-12-23; revisão 1 com API por handle, `REQUIRES`/`PRIV_REQUIRES` corrigidos, `_Static_assert`, laço sem polling, componentes v0.2.0 e testes Unity no host, validada em 2026-12-23)
  - [x] Lab 03 — concluído (spec aprovada, EIM + Docker + `dependencies.lock` + `README.md`, builds local e Docker validados em `esp32` em 2026-12-23; revisão 1 com build reproduzível comprovado host = Docker, imagem por digest, artefatos via BuildKit, cache do Component Manager e `check_env.sh --strict`, validada em 2026-12-23)
  - [x] Lab 04 — concluído (spec aprovada, pipeline com fila, ring buffer, mutex, semáforo de contagem e event group + `README.md`, build validado em `esp32` e `esp32c3` e execução validada no QEMU e em placa em 2026-12-23)
  - [x] Lab 05 — concluído (spec aprovada, ISRs de GPIO em IRAM + fila, GPTimer × `esp_timer` com medição de intervalo e latência + `README.md`, build e medições validados em placa `esp32` em 2026-12-23; botão e LED sem teste físico)
  - [ ] Projeto 1.1 · [ ] Projeto 1.2 · [ ] Projeto 1.3
- **Módulo 2:** [ ] Lab 06 · [ ] Lab 07 · [ ] Lab 08 · [ ] Lab 09 · [ ] Lab 10 · [ ] Projeto 2.1 · [ ] Projeto 2.2 · [ ] Projeto 2.3
- **Módulo 3:** [ ] Lab 11 · [ ] Lab 12 · [ ] Projeto 3.1 · [ ] Projeto 3.2 · [ ] Projeto 3.3
- **Módulo 4:** [ ] Lab 13 · [ ] Lab 14 · [ ] Lab 15 · [ ] Lab 16 · [ ] Projeto 4.1 · [ ] Projeto 4.2 · [ ] Projeto 4.3
- **Módulo 5:** [ ] Lab 17 · [ ] Lab 18 · [ ] Projeto 5.1 · [ ] Projeto 5.2 · [ ] Projeto 5.3
- **Módulo 6:** [ ] Lab 19 · [ ] Lab 20 · [ ] Lab 21 · [ ] Lab 22 · [ ] Projeto 6.1 · [ ] Projeto 6.2 · [ ] Projeto 6.3

> Itens concluídos ganham uma linha própria com data e resumo, como os do Módulo 1. Pastas: labs em `labs/lab_XX_<slug>/`, projetos em `projects/proj_X_Y_<slug>/`.


* **Alvo padrão:** ESP32 genérico (`ESP32-D0WD` / DevKit WROOM-32)
* **Notas de portabilidade:** Sempre que aplicável, documentar diferenças para `ESP32-C3`, `ESP32-C6`, `ESP32-S3` e `ESP32-P4`.
* **Ambiente local:** EIM (*Espressif Installation Manager*) + Docker (CI / builds reprodutíveis).

---

## Módulo 1: Ambiente, Arquitetura e Componentes

* \[x\] **Lab 01 — Estrutura de Projeto, Logs e Memória**
  * `CMakeLists.txt`, `sdkconfig.defaults`, níveis de `ESP_LOGx`, inspeção de heap livre e `partitions.csv`.
* \[x\] **Lab 02 — Criação de Componentes Reutilizáveis (`components/`)**
  * Isolar drivers e regras de negócio com `CMakeLists.txt`, `include/`, `idf_component.yml` e `Kconfig` próprio.
* \[x\] **Lab 03 — Ambientes Isolados (EIM + Docker para Build/CI)**
  * Travar versões no EIM, versionar `dependencies.lock` e criar `Dockerfile` mínimo para CI/projetos legados.
* \[x\] **Lab 04 — FreeRTOS na Prática (Multitarefa e IPC)**
  * `xTaskCreatePinnedToCore` (Core 0: rádio/rede, Core 1: aplicação/UI), `xQueue`, `Mutex`, `Semaphore`, `EventGroups` e `Ring Buffers`.
* \[x\] **Lab 05 — Interrupções (GPIO ISR) e Timers**
  * Tratamento rápido em `IRAM_ATTR` despachando para *tasks*, junto com `esp_timer` e `GPTimer`.

### Projetos Finais — Módulo 1

* \[ \] **Projeto 1.1 — Cronômetro de Bancada com Eventos e Estatística**
  * `esp_timer` / `GPTimer` + interrupções externas (`GPIO ISR` + `IRAM_ATTR`) em dois pinos (início e fim), enviando leituras em µs via `xQueue` para uma *task* no Core 1 calcular média, desvio padrão e exibir via `ESP_LOG`.
* \[ \] **Projeto 1.2 — Monitor de Saúde do Sistema (Componente Reutilizável)**
  * Componente `components/sys_monitor/` com `Kconfig` próprio rodando em baixa prioridade para reportar heap livre, *high watermark* de *stack* de cada tarefa e uso aproximado de CPU.
* \[ \] **Projeto 1.3 — Ambiente de Build Reprodutível com CI**
  * Vai além do Lab 03: workflow de **GitHub Actions** que compila labs/projetos em matriz (`espressif/idf` com versão fixada em `.idf-version`), contexto de `docker build` na raiz do repositório para incluir `components/` compartilhados, verificação de `dependencies.lock` atualizado e publicação dos binários como artefatos.

---

## Módulo 2: Periféricos e Aquisição de Sinais

* \[ \] **Lab 06 — GPIO Digital, Debounce e PWM (LEDC)**
  * Entradas com *debounce* não-bloqueante e PWM de alta resolução via `driver/ledc.h` (*fade* por hardware).
* \[ \] **Lab 07 — Leituras Analógicas (ADC Oneshot e Contínuo/DMA)**
  * Leitura calibrada em mV (`esp_adc/adc_oneshot.h` + `adc_cali`) e amostragem rápida via `adc_continuous` (DMA). *(Priorizar ADC1 com Wi-Fi ativo).*
* \[ \] **Lab 08 — Touch Capacitivo Nativo**
  * Leitura e filtragem de ruído nos pinos capacitivos do ESP32 genérico com o driver novo `driver/touch_sens.h` (componente `esp_driver_touch_sens`, touch V1 no ESP32); não usar o legado `driver/touch_pad.h`.
* \[ \] **Lab 09 — Barramentos I2C e SPI com DMA**
  * Empacotar um sensor real em um **componente próprio** usando `i2c_master` e `spi_master` com DMA.
* \[ \] **Lab 10 — Periféricos Especiais (PCNT e RMT)**
  * Contagem de pulsos em hardware (`pulse_cnt`) e geração precisa de pulsos (`rmt_tx`) para WS2812B / IR.

### Projetos Finais — Módulo 2

* \[ \] **Projeto 2.1 — Tacômetro / Encoder Óptico de Precisão**
  * `PCNT` (`pulse_cnt`) para contar pulsos de um disco óptico ou *encoder* rotativo aliado a `GPTimer` de janela fixa e PWM (`LEDC`) para estabilizar a velocidade de um motor DC.
* \[ \] **Projeto 2.2 — Osciloscópio / Capturador Rápido de Sinais Analógicos**
  * `ADC1` em modo contínuo com DMA (`adc_continuous` + `adc_cali`) amostrando formas de onda em alta taxa e despachando blocos calibrados em mV para cálculo de pico-a-pico e RMS.
* \[ \] **Projeto 2.3 — Painel Capacitivo com Feedback Visual (RMT + I2C)**
  * Sensor ambiental **I2C** (ex.: BME280/BH1750) em componente próprio, navegação por **Touch Capacitivo** nativo e alertas visuais em fita **WS2812B** via `RMT`.

---

## Módulo 3: Persistência e Serial (PC e Celular via OTG)

* \[ \] **Lab 11 — Armazenamento NVS e LittleFS**
  * Persistência de calibração/configurações na NVS e gravação de *logs* CSV/JSON offline em LittleFS na flash interna. *(SD Card via SPI é extensão opcional, pois exige hardware extra.)*
* \[ \] **Lab 12 — Comunicação Serial (UART e OTG para Celular)**
  * Protocolo com *framing* e fila de eventos pela UART. O ESP32 genérico **não tem USB nativo**: o celular (host USB via cabo OTG) fala com o chip conversor USB-UART da DevKit (CP2102/CH340), que fica ligado à UART0. Notas sobre USB Serial/JTAG e TinyUSB no S3/C3/C6/P4.

### Projetos Finais — Módulo 3

* \[ \] **Projeto 3.1 — Datalogger Autônomo com Buffer Offline**
  * Gravação periódica de registros CSV/JSON em **LittleFS** com rotação simples de arquivos e parâmetros de calibração (offset/escala) salvos na **NVS**.
* \[ \] **Projeto 3.2 — Interface de Bancada para Celular Android via OTG**
  * Protocolo serial compacto (*delimiting*, *checksum* e fila de eventos `UART`) para envio de comandos e recebimento de leituras contínuas via cabo USB-OTG sem rede (celular como host USB, conversor USB-UART da placa no meio).
* \[ \] **Projeto 3.3 — Sistema de Calibração Interativa via CLI Serial**
  * Console de comandos pela `UART` para consultar/alterar valores da **NVS**, ajustar limiares, testar periféricos e exportar arquivos do **LittleFS** em texto formatado.

---

## Módulo 4: Conectividade Wi-Fi e Protocolos IP

* \[ \] **Lab 13 — Wi-Fi Station, SoftAP e Wi-Fi Manager (Provisioning)**
  * Máquina de estados via `esp_event`, reconexão com *backoff* exponencial, modo `AP+STA` e provisionamento web/BLE.
* \[ \] **Lab 14 — Sockets BSD (TCP/UDP) e mDNS**
  * Troca de pacotes leves por UDP/TCP na rede local e descoberta automática via mDNS (ex.: `esp32-lab.local`).
* \[ \] **Lab 15 — HTTP/HTTPS e WebSockets**
  * Servidor web embarcado (`esp_http_server`) com WebSockets em tempo real e cliente seguro (`esp_http_client` + TLS).
* \[ \] **Lab 16 — MQTT Profissional (`esp-mqtt`)**
  * QoS 1/2, *Last Will and Testament* (LWT) e reconexão resiliente.

### Projetos Finais — Módulo 4

* \[ \] **Projeto 4.1 — Estação de Telemetria em Tempo Real (WebSocket + mDNS)**
  * Servidor `esp_http_server` acessível via `esp32-estacao.local` (`mDNS`) com página leve atualizada por **WebSockets** para visualizar leituras e acionar saídas PWM.
* \[ \] **Projeto 4.2 — Nó de Monitoramento MQTT Resiliente**
  * Publicação via `esp-mqtt` com **QoS 1**, *Last Will and Testament* (LWT), reconexão Wi-Fi com *backoff* exponencial e provisionamento via **SoftAP** (Wi-Fi Manager).
* \[ \] **Projeto 4.3 — Coletor Local de Baixa Latência (UDP + HTTPS)**
  * Pacotes binários leves via **UDP** na rede local combinados com envio periódico autenticado via **HTTPS** (`esp_http_client` + certificate bundle) para API externa.

---

## Módulo 5: Comunicação Direta Sem Roteador (RF Local)

* \[ \] **Lab 17 — ESP-NOW (Unicast, Broadcast e Coexistência Wi-Fi)**
  * Structs binárias, criptografia PMK/LMK, callback de entrega e sincronização de canal com Wi-Fi STA.
* \[ \] **Lab 18 — Bluetooth (BLE GATT e nota sobre Classic)**
  * Servidor/cliente GATT com **NimBLE** para notificações e comandos no celular.

### Projetos Finais — Módulo 5

* \[ \] **Projeto 5.1 — Rede Estrela ESP-NOW para Múltiplos Sensores**
  * Vários nós enviando *structs* binárias criptografadas (PMK/LMK) para um *gateway* com Wi-Fi STA simultâneo e sincronização automática de canal RF.
* \[ \] **Projeto 5.2 — Controle e Telemetria de Bolso via BLE (NimBLE)**
  * Servidor **BLE GATT** com serviços customizados de leitura, escrita e `Notify` para ler medidas e ajustar parâmetros pelo smartphone sem derrubar a internet do celular.
* \[ \] **Projeto 5.3 — Bridge ESP-NOW ↔ BLE**
  * ESP32 atuando como ponte local: recebe pacotes rápidos de sensores remotos via **ESP-NOW** em campo e retransmite sob demanda via **BLE** para o smartphone do operador.

---

## Módulo 6: Confiabilidade, Energia e Produção

* \[ \] **Lab 19 — Sleep Modes (Light Sleep e Deep Sleep)**
  * Despertar por timer RTC, pino externo (`ext0` / `esp_sleep_enable_ext1_wakeup_io`) ou touch (`touch_sens`), estado em `RTC_DATA_ATTR` e ciclo completo de bateria. *(No ESP32, `ext0` não combina com touch/ULP.)*
* \[ \] **Lab 20 — Watchdogs (TWDT/IWDT) e Core Dump**
  * Configuração de `esp_task_wdt`, proteção de *brownout* e leitura de *Core Dump* na Flash.
* \[ \] **Lab 21 — Atualização Remota (OTA) com Rollback**
  * Partições `ota_0`/`ota_1`, atualização via HTTPS e validação automática de boot saudável.
* \[ \] **Lab 22 — Projeto Integrador de Produção**
  * Arquitetura em **componentes**: sensor → fila/buffer → MQTT ou ESP-NOW → fallback LittleFS → Wi-Fi Manager → OTA e Watchdog ativos.

### Projetos Finais — Módulo 6

* \[ \] **Projeto 6.1 — Sensor Ambiental de Ultrabaixo Consumo (Deep Sleep + ESP-NOW)**
  * Ciclo *acordar por timer RTC → ler sensor → transmitir via ESP-NOW → dormir*, com contadores/médias em `RTC_DATA_ATTR` e despertar manual por botão (`ext0`/`ext1`) ou touch.
* \[ \] **Projeto 6.2 — Firmware Auto-recuperável com Diagnóstico de Falha**
  * `esp_task_wdt` (TWDT) nas *tasks* críticas, tratamento de *brownout*, **Core Dump na Flash** e comando de teste para provocar falha e inspecionar o *backtrace* pós-boot.
* \[ \] **Projeto 6.3 — Frota de Nós com Atualização Remota (OTA + Rollback Seguro)**
  * Partições `ota_0`/`ota_1`, download via HTTPS e validação automática antes de chamar `esp_ota_mark_app_valid_cancel_rollback`.

---

## Prompt-Base para Geração dos Tutoriais

```markdown
Gere o tutorial e o código completo para o **[Lab XX - Nome do Lab]** usando **ESP-IDF v6.x** (C padrão).

Alvo padrão: **ESP32 genérico (ESP32-D0WD / DevKit WROOM-32)**. Se algum detalhe variar significativamente em ESP32-C3, ESP32-C6, ESP32-S3 ou ESP32-P4, adicione uma breve nota comparativa ao final.

Requisitos técnicos obrigatórios:
1. Use exclusivamente as APIs modernas e estáveis do **ESP-IDF v6.x** (evite drivers deprecated da série v4/v5).
2. Estruture o projeto de forma modular com `main/app_main.c` e, sempre que fizer sentido, crie um **componente reutilizável** em `components/<nome>/` contendo `CMakeLists.txt`, `include/`, `Kconfig` (se houver parâmetros configuráveis) e `idf_component.yml`.
3. Não coloque lógica bloqueante em ISRs ou callbacks de evento. Inclua tratamento explícito de erros (`esp_err_t`), logs (`ESP_LOGI`/`ESP_LOGE`) e liberação adequada de recursos.
4. Explique ao final: (a) a arquitetura de tarefas, núcleos e memória, (b) os ajustes necessários em `sdkconfig.defaults` / `menuconfig`, e (c) armadilhas comuns desse recurso em produção.
5. Inclua no `README.md` um esquema de pinagem da placa (pino físico, GPIO, periférico e ligação) e aguarde a aprovação da spec em `plans/TASK-Lab XX.md` antes de implementar qualquer código.
```

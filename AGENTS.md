# AGENTS.md — Guia de Desenvolvimento ESP-IDF v6.x

## Contexto do Repositório
Série modular de tutoriais, laboratórios e projetos práticos para desenvolvimento profissional com **ESP-IDF v6.x** em C padrão, acompanhada pelo arquivo `plan.md`.

- **Alvo padrão:** ESP32 genérico (`esp32` / ESP32-D0WD / DevKit WROOM-32).
- **Notas multiplataforma:** Sempre que um periférico, pino de strapping, consumo ou API variar de forma relevante em **ESP32-C3, ESP32-C6, ESP32-S3 ou ESP32-P4**, adicione uma seção curta comparativa ao final do `README.md` do exemplo.
- **Gerenciador de ambiente:** ESP-IDF gerenciado localmente via **EIM** (não presumir instalação global fixa; Docker apenas nos labs/fluxos de CI).

## Estrutura de Pastas
- `plan.md` — Checklist oficial dos 22 labs e 18 projetos finais.
- `labs/lab_XX_<slug>/` — Cada laboratório deve ser um projeto ESP-IDF independente e compilável.
- `projects/mod_XX_<slug>/` — Projetos finais práticos de cada módulo.
- `components/<nome>/` — Componentes reutilizáveis (quando compartilhados entre labs/projetos) ou dentro de `<projeto>/components/<nome>/`.

Cada projeto de lab ou exemplo **deve obrigatoriamente** conter:
- `CMakeLists.txt` (raiz) e `main/CMakeLists.txt`
- `main/app_main.c` e headers de configuração (`include/` ou `main/board_config.h`)
- `sdkconfig.defaults` (e `partitions.csv` quando houver NVS customizada, LittleFS, OTA ou binários grandes)
- `idf_component.yml` (se usar componentes do Registry ou locais)
- **`README.md` obrigatório** (um para cada exemplo, detalhando o funcionamento, build e uso)

## Regras Técnicas Obrigatórias
1. **APIs modernas do ESP-IDF v6.x:** Use exclusivamente drivers e APIs estáveis da série v6.x. Não use headers ou funções *deprecated* das séries v4/v5.
2. **Modularidade:** Separe lógica de periféricos/protocolos em componentes reutilizáveis contendo `CMakeLists.txt`, `include/`, `Kconfig` (para parâmetros configuráveis) e `idf_component.yml` quando fizer sentido.
3. **Tempo real e não-bloqueio:** Nunca coloque código bloqueante, logs pesados ou alocação dinâmica dentro de ISRs (`IRAM_ATTR`) ou callbacks de evento. Use filas (`xQueue`), notificações de task ou event groups para despachar processamento.
4. **Confiabilidade e memória:** Trate explicitamente retornos `esp_err_t` (`ESP_ERROR_CHECK` apenas na inicialização crítica ou tratamento gracioso em runtime), use `ESP_LOGI`/`ESP_LOGW`/`ESP_LOGE` com `TAG` por módulo e libere recursos corretamente.
5. **Reprodutibilidade:** Documente alterações necessárias de `menuconfig` diretamente em `sdkconfig.defaults`.
6. **Documentação por exemplo (`README.md`):** Nenhum lab ou projeto é considerado concluído sem o seu próprio `README.md` completo dentro da pasta do exemplo, contendo:
   - Objetivo e pré-requisitos de hardware/ligações (pinout);
   - Comandos de build, flash e monitor (`idf.py`);
   - Arquitetura de tarefas, núcleos (`Core 0`/`Core 1`) e uso de memória;
   - Explicação das configurações em `sdkconfig.defaults` / `menuconfig`;
   - Armadilhas comuns em produção e notas para outras variantes da família ESP32.

## Fluxo de Trabalho do Agente
Ao receber um pedido para implementar um lab ou projeto:
1. Consulte o item correspondente no `plan.md`.
2. Crie a estrutura na pasta correta sem alterar outros labs já concluídos.
3. Escreva código limpo, comentado apenas onde a intenção não for óbvia.
4. Gere o **`README.md` específico daquele exemplo** seguindo todos os itens da regra 6.
5. Se o ambiente ESP-IDF estiver ativo no terminal, valide o build com `idf.py set-target esp32 && idf.py build`.
6. Ao concluir e validar (incluindo o `README.md`), marque o checkbox correspondente em `plan.md` como `[x]`.


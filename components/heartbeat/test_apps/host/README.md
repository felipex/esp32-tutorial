# Testes no host — `heartbeat_pattern`

Testes de unidade (Unity) da lógica pura do componente `heartbeat` (`heartbeat_pattern_eval()` e `heartbeat_config_validate()`), compilados para o target **`linux`** do ESP-IDF. Rodam no PC, sem placa.

No target `linux`, o `CMakeLists.txt` do `heartbeat` compila apenas `heartbeat_pattern.c`; `heartbeat.c` e a dependência `led_driver` (GPIO) ficam de fora. A regra `if: "target != linux"` no `idf_component.yml` impede o Component Manager de puxar o `led_driver`.

## Pré-requisitos

O target `linux` é *preview* no ESP-IDF v6.1 e precisa da `libbsd` no sistema:

```bash
sudo apt install libbsd-dev   # Debian/Ubuntu
```

## Rodar localmente (EIM)

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd components/heartbeat/test_apps/host
idf.py --preview set-target linux
idf.py build
./build/heartbeat_host_test.elf
```

## Rodar em Docker (sem instalar `libbsd-dev`)

A partir da raiz do repositório:

```bash
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$PWD/components:/components" \
  -w /components/heartbeat/test_apps/host \
  espressif/idf:v6.1 \
  bash -c 'idf.py --preview set-target linux && idf.py build && ./build/heartbeat_host_test.elf'
```

O executável retorna `0` quando todos os testes passam e `1` em caso de falha, o que permite usá-lo em CI.

## Saída esperada

```text
./main/test_heartbeat_pattern.c:90:test_inicio_do_ciclo_acende:PASS
...
./main/test_heartbeat_pattern.c:97:test_validacao_de_config:PASS

-----------------------
8 Tests 0 Failures 0 Ignored
OK
```

## Referências

- [ESP-IDF v6.1 — Running Applications on Host](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/host-apps.html)
- [ESP-IDF v6.1 — Unit Testing in ESP32 (Unity)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/unit-tests.html)

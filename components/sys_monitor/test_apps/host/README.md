# Testes no host — `sys_monitor_calc`

Testes de unidade (Unity) do cálculo puro do componente `sys_monitor` (`sys_monitor_calc_compare()` e `sys_monitor_calc_core_load()`), compilados para o target **`linux`** do ESP-IDF. Rodam no PC, sem placa.

No target `linux`, o `CMakeLists.txt` do componente compila apenas `sys_monitor_calc.c`; a task e a coleta (`sys_monitor.c`) ficam de fora.

## Rodar em Docker

A partir da raiz do repositório:

```bash
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$PWD/components:/components" \
  -w /components/sys_monitor/test_apps/host \
  espressif/idf:v6.1 \
  bash -c 'idf.py --preview set-target linux && idf.py build && ./build/sys_monitor_host_test.elf'
```

## Rodar localmente (EIM)

O target `linux` é *preview* no ESP-IDF v6.1 e precisa da `libbsd` (`sudo apt install libbsd-dev` no Debian/Ubuntu).

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd components/sys_monitor/test_apps/host
idf.py --preview set-target linux
idf.py build
./build/sys_monitor_host_test.elf
```

O executável retorna `0` quando todos os testes passam e `1` em caso de falha.

## Saída esperada

```text
./main/test_sys_monitor_calc.c:113:test_uso_normal:PASS
...
9 Tests 0 Failures 0 Ignored
OK
```

## Referências

- [ESP-IDF v6.1 — Running Applications on Host](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/host-apps.html)
- [ESP-IDF v6.1 — Unit Testing in ESP32 (Unity)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/unit-tests.html)

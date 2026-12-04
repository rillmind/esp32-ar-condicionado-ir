# PlatformIO no VSCodium

Configurado em 26/11/2026 nesta máquina (Fedora, VSCodium 1.143).

## Extensão

- Instalada: **pioarduino IDE** (`pioarduino.pioarduino-ide`), da Open VSX.
- A extensão oficial `platformio.platformio-ide` não está na Open VSX e exige a extensão C/C++
  da Microsoft, que não está disponível para o VSCodium.
- O pioarduino é um fork mantido pela comunidade ESP32. Usa os mesmos comandos e o mesmo
  `platformio.ini`.
- Na primeira abertura, ela instala o PlatformIO Core com Python próprio em `~/.platformio`.
  Leva alguns minutos.

## Ambientes (`platformio.ini`)

| Ambiente | Compila | Uso |
|---|---|---|
| `teste_hardware` (padrão) | `firmware/teste_hardware/` | Teste de bancada (`docs/hardware-real.md`) |
| `r6` | `sketch.ino` | Entrega R6; o arquivo continua na raiz porque o Wokwi exige |

Versões fixas: plataforma `espressif32@6.10.0` (Arduino-ESP32 2.0.17), IRremoteESP8266 2.8.6,
DHT 1.4.6 e Adafruit Unified Sensor 1.1.15. Não subir para o core 3.x sem testar: a
IRremoteESP8266 2.8.6 não é compatível com ele.

## Uso

1. Abrir esta pasta no VSCodium e esperar a instalação do PlatformIO Core terminar.
2. Na barra inferior, escolher o ambiente (`env:teste_hardware` ou `env:r6`).
3. ✓ compila, → grava, 🔌 abre o monitor serial (115200; digitar o comando e Enter).

Pelo terminal: `pio run -e teste_hardware -t upload` e `pio device monitor`.

## Permissão da porta USB (uma vez)

O usuário não está no grupo `dialout`, então o upload falha com "permission denied":

```sh
sudo usermod -aG dialout $USER
```

Depois, sair e entrar de novo na sessão. A placa aparece como `/dev/ttyUSB0` ou `/dev/ttyACM0`.
Se o upload parar em "Connecting...", segurar o botão BOOT. Usar cabo USB que transmita dados.

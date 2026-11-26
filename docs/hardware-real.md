# Hardware real: inventário, projeto possível e roteiro de testes

Escrito em 23/11/2026 a partir de duas fotos. **Nada aqui foi testado no hardware.**
Restrição: usar só as peças das fotos.

## 1. Inventário

| Peça | Identificação | Confiança |
|---|---|---|
| Placa maior | ESP32 DevKitC V4 (texto no verso) | Alta |
| Módulo azul | GY-521, normalmente com MPU-6050 | Alta |
| Módulo preto pequeno | Provável MAX30102; só o verso aparece | Média-alta |
| Protoboard | Mini, cerca de 170 furos | Alta |
| LED amarelo | LED comum, parece de 8 ou 10 mm | Alta no tipo |
| Resistor | Um só, valor ilegível | Baixa |
| Placa de controle remoto | 2×AAA, `TD-10577` / `3062`, LED IR provável | Alta no tipo, modelo desconhecido |
| Jumpers | Vários; o marrom tem uma ponta solta | Alta |

Na foto o laranja parece ir ao GPIO 21, o verde ao GPIO 22 e o vermelho ao 3V3. É leitura
visual: refazer a fiação pela seção 4.

Previstos no README e ausentes nas fotos: DHT22, TSOP38238, 2N2222, relé e o segundo resistor.

## 2. O ar-condicionado

Marca lembrada como "ergin"; **hipótese: Elgin**, a confirmar na etiqueta.

- O firmware da R6 está fixo em `SAMSUNG_AC`.
- A IRremoteESP8266 não tem protocolo com o nome Elgin nem o ZH/LT-01 (código consultado: 2.9.0).
- A arduino-heatpumpir e a ESPHome citam **Elgin** entre as marcas do controle **ZH/LT-01**
  (a da ESPHome deriva da primeira, então não são duas confirmações independentes).
- Isso **não garante** o modelo em questão: uma marca pode usar vários protocolos.
- Primeiro teste: ZH/LT-01. Se falhar, varrer os protocolos da biblioteca.

## 3. O que dá para fazer

| Função | Peças | Situação |
|---|---|---|
| Enviar comandos ao ar | ESP32 + LED IR | Depende do protocolo |
| Controle pelo celular, API, timer, agenda | Wi-Fi do ESP32 | Viável, não implementado |
| Confirmar que o ar ligou | MPU na carcaça ou na aleta | Precisa de calibração |
| Temperatura aproximada | Sensor interno do MPU | Mede o chip, não a sala |
| Acionar aproximando o dedo | MAX30102 | Se o módulo for confirmado |
| Indicar o estado | LED amarelo | Viável |

Não dá: copiar o controle original (não há receptor IR; o MAX30102 é lento para 38 kHz),
medir umidade interna, usar relé ou ter longo alcance (sem transistor).

## 4. Ligação proposta

| De | Para |
|---|---|
| GY-521 e MAX: SDA / SCL | GPIO 21 / GPIO 22 |
| GY-521 VCC, MAX VIN | 3V3 |
| GY-521 GND, MAX GND | GND |
| LED IR, ânodo | GPIO 4 |
| LED amarelo, ânodo | GPIO 18 |
| Os dois cátodos | juntos -> resistor -> GND |

Cuidados:

- Antes de ligar, confirmar resistor de pelo menos 150 Ω (220 Ω é bom). Nunca ligar LED sem ele.
- Tirar as pilhas do controle. Dessoldar o LED e marcar a polaridade; a perna longa pode estar cortada.
- O amarelo enfraquece durante o envio IR, porque divide o resistor.
- No MAX, o jumper 1V8/3V3 parece definir o nível dos pull-ups. Se ele não aparecer no I2C,
  conferir se está em 3V3; só alterar depois de identificar a placa pela frente.
- O GPIO 18 substitui o GPIO 5 sugerido antes, que é um pino de boot.
- Não abrir o ar nem mexer na rede elétrica; o MPU vai só por fora, longe do ventilador.

## 5. Firmware de teste

Código em `firmware/teste_hardware/teste_hardware.cpp`; o `.ino` ao lado só existe para o
Arduino IDE abrir a pasta. O `sketch.ino` da R6 não foi alterado.
Compila no PlatformIO, ambiente `teste_hardware` (ver `docs/platformio.md`), com
IRremoteESP8266 2.8.6 e Arduino-ESP32 2.0.17. O core 3.x não foi testado.

Serial em 115200, fim de linha "Nova linha":

| Comando | Faz |
|---|---|
| `i2c` | Lista endereços e identifica os sensores |
| `vib` | Mede vibração, posição e temperatura do chip |
| `max` | Lê a temperatura do chip do MAX30102 |
| `led` | Alterna o LED amarelo |
| `irled` | Pisca o LED IR por 5 s |
| `elgin on` / `elgin off` | ZH/LT-01, frio, 24 °C |
| `lista` | Protocolos da biblioteca |
| `p <n> on/off [modelo]` | Envia um protocolo |
| `varrer [n]` / `parar` | Tenta "ligar" a cada 5 s / para |

## 6. Roteiro

- [ ] 1. Fotografar a etiqueta do ar (marca/modelo), o controle dele e as frentes dos módulos.
- [ ] 2. Ler ou medir o resistor.
- [ ] 3. Montar a seção 4 e gravar o firmware (`docs/platformio.md`).
- [ ] 4. `i2c`: esperado 0x68 (MPU) e 0x57 (MAX, ID 0x15).
- [ ] 5. `led` e `irled` (pela câmera frontal; algumas filtram IR).
- [ ] 6. A menos de 1 m do ar: `elgin on`, aguardar; depois `elgin off`.
- [ ] 7. Se nada: ar desligado, `varrer`; ao reagir, `parar` e anotar o número.
      Repetir o candidato com `p <n> on` e `p <n> off`. Alguns protocolos têm vários modelos,
      que a varredura não percorre. Não ficar ligando e desligando: aguardar 3 min entre partidas.
- [ ] 8. Com o ar desligado, ventilando e resfriando, fazer 5 medidas `vib` de cada.

## 7. Decisões pendentes

- Marca e modelo do ar.
- O professor aceita MPU/MAX no lugar do DHT22? O README promete temperatura e umidade.
- Há acesso a ferro de solda?
- Depois do IR funcionar: página local ou integração com API? Quais funções entram?

Próximas etapas após o teste: adaptar o firmware principal, confirmar por vibração, Wi-Fi e agenda.

## 8. Fontes

- https://github.com/crankyoldgit/IRremoteESP8266
- https://github.com/ToniA/arduino-heatpumpir (ZHLT01HeatpumpIR)
- https://github.com/esphome/esphome/tree/dev/esphome/components/zhlt01
- https://esphome.io/components/climate/climate_ir/
- https://components101.com/node/3060 (pull-ups do MAX30102)
- https://forum.arduino.cc/t/max30100-max30102-sensors/863129

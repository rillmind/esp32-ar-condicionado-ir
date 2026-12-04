# Versão para apresentação (`env:ar_simples`)

Firmware em `firmware/ar_simples/ar_simples.cpp` (um arquivo, comentado pelos itens A a F do
professor). É o ambiente padrão do PlatformIO. Testado em 04/12/2026 no Carrier piso-teto do IFPE
(protocolo COOLIX).

## Usar

1. Ligar o ESP32.
2. No celular, entrar na rede **ArCondicionado** (senha **arcondicionado**).
3. Abrir **http://192.168.4.1**.

A página tem: ligar/desligar, temperatura (16 a 30 °C), modo (frio, ventilar, seco, auto),
ventilador (auto, baixo, médio, alto), aletas (paradas/movendo), sleep timer (30 min, 1 h, 2 h) e
busca de protocolo. O protocolo padrão é COOLIX; o encontrado na busca fica salvo.

## Como funciona

Cada botão é um link (`/ligar`, `/mais`, `/modo?v=1`...). O ESP32 lê o endereço, muda a variável e
chama `enviarComando()`, que monta o estado do ar e a biblioteca IRremoteESP8266 transforma no sinal
do protocolo escolhido, enviado pelo LED IR no GPIO 4. Com o ar desligado, mudar ajustes só guarda o
valor (mandar o comando o ligaria).

No COOLIX as aletas são um botão de alternar: o comando delas só vai quando o botão é tocado.

## Busca por grupos

O ESP32 manda "ligar" com metade dos candidatos (1 por segundo) e a página pergunta se o ar
apitou. Apitou: o protocolo está nesse grupo; não apitou: está na outra metade. Repete até sobrar
um. Com 65 protocolos: no máximo 8 rodadas (contra ~5,5 min testando um por um). Um candidato que
sobrou por eliminação é testado sozinho antes de ser salvo; se nenhum apitar, a página avisa.

Se o ar apitar no meio de um grupo, "Apitou! Parar aqui" corta os candidatos para os protocolos
enviados até aquele toque (um ou dois a mais por atraso não atrapalham) e a busca continua só neles.
Se só um tinha sido enviado, é ele. "Cancelar" encerra a busca sem mudar nada.

## Protocolos conhecidos

Todo protocolo achado entra numa lista salva no ESP32 (começa com COOLIX). Na página, "Já
funcionaram" mostra a lista: um toque usa o protocolo, sem buscar de novo; "Esquecer" tira o atual.
A lista guarda protocolos, não aparelhos (vários ares podem usar o mesmo).

## LED de aviso

Pisca uma vez a cada comando enviado pelo LED IR (botões, busca e sleep timer).
GPIO 18 → resistor de 1 kΩ → perna longa de um LED comum; perna curta no GND.

## Limites

- O ESP32 não sabe se o ar ligou de verdade nem acompanha o controle original.
- Só o protocolo e a lista ficam salvos; temperatura, modo e o resto voltam ao padrão ao religar.
- Alcance: com o LED direto no GPIO (resistor de 180 Ω) é de poucos centímetros. Para mais, usar o
  transistor S9014 com o LED no 5 V e um resistor menor (ex.: 47 Ω).

A versão completa, com diagnóstico (medição, receptor, Wi-Fi de casa), continua em
`firmware/ar_web/` (`env:ar_web`), documentada em `docs/ar-web.md`.

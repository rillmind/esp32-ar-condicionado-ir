# Controle do ar pela web (`env:ar_web`)

Firmware em `firmware/ar_web/` (`ar_web.cpp` + página em `pagina.h`).
Gravado e testado pela serial em 03/12/2026. Ainda não testado num ar de verdade.

## Usar pela rede de casa

1. Com o ESP no USB, abrir o monitor serial (115200) e digitar `wifi <rede> <senha>`.
   O nome da rede pode ter espaços; a senha é o que vem depois do último espaço.
2. A serial mostra `[WIFI] conectado em "...": http://192.168.x.y ou http://arcondicionado.local`.
3. Abrir esse endereço em qualquer aparelho da mesma rede.
4. Botão grande liga/desliga; − e + mudam a temperatura (16 a 30 °C, modo frio, ventilador automático).

A rede fica salva. Nas próximas vezes basta ligar o ESP (USB ou fonte de 5 V). O IP pode mudar
se o roteador quiser; `wifi` sem argumentos mostra o atual. Fixar o IP no roteador (reserva de
DHCP) evita isso. O `.local` não funciona em todo Android.

## Rede própria do ESP (reserva)

Sem rede salva, ou se a rede de casa não conectar em 20 s, o ESP cria a rede
**ArCondicionado-37EC**, senha **arcondicionado** (o final muda conforme a placa), com a página em
**http://192.168.4.1**. Ela é desligada 60 s depois de o ESP conectar na rede de casa.

Enquanto a rede própria está ligada, o ESP para de procurar a rede de casa (a busca troca o
canal do rádio e derrubava quem estava conectado nele). Ele tenta de novo a cada 2 min, e só se
ninguém estiver na rede própria. Num lugar sem a rede de casa, `wifi esquecer` evita até isso.
`wifi esquecer` apaga a rede salva e volta a usar só a rede própria.

Com o ar desligado, mudar a temperatura só guarda o valor. Ele é enviado ao ligar, porque
mandar o comando com o ar desligado poderia ligá-lo.

## Descobrir o protocolo (na própria página)

Card "Descobrir o protocolo": com o ar desligado e o LED apontado para o painel, "Procurar
protocolo" manda "ligar" com um protocolo a cada 5 s (65 ao todo, cerca de 5,5 min). A ordem começa
pelas marcas comuns no Brasil: CARRIER_AC64, MIDEA, COOLIX, GREE, LG, LG2, SAMSUNG_AC,
WHIRLPOOL_AC, TCL112AC e ZH/LT-01. Quando o ar apitar ou ligar, "Funcionou!" salva o protocolo
enviado por último. Se a reação vier atrasada, confirmar com Ligar/Desligar e, se preciso, escolher
o anterior em Configurações. Pela serial: `procurar`, `parar`, `funcionou`.

## Configurações (na própria página)

- **Protocolo:** começa em ZH/LT-01 (Elgin). Se o ar não responder, trocar e tentar ligar de novo.
  Fica salvo no ESP.
- **Pino do LED IR:** "Automático" procura ao ligar o pino com o resistor de 1 kΩ e o S9014
  (ele lê nível baixo com o pull-up interno). Se não achar, usa o GPIO 4.
- **Wi-Fi de casa:** o mesmo que o comando `wifi` da serial. A página mostra o novo endereço;
  anotar antes de a rede própria ser desligada (60 s).

## Serial (115200)

`on` | `off` | `t <16-30>` | `estado` | `pinos` (diagnóstico da fiação) |
`wifi` (endereço atual ou motivo da falha) | `wifi <rede> <senha>` | `wifi esquecer` |
`redes` (redes 2.4 GHz que o ESP enxerga) | `piscar` (LED IR por 5 s, para ver pela câmera do
celular; também `POST /api/piscar`) |
`procurar` / `parar` / `funcionou` | `medir` (tensão no GPIO 4 com pull-up/pull-down: ~1 V = LED ligado certo até o GND; ~3 V = não passa
corrente, LED invertido ou mau contato)

## Receptor IR (GPIO 14) e auto-teste

Receptor de 3 pernas (tipo VS1838B/TSOP): OUT no GPIO 14, GND no GND e VCC no 3V3 por um resistor
de 1 kΩ (protege se a ordem das pernas estiver errada). Tudo que ele decodifica aparece na serial
como `[RX] ...` (útil para ver o protocolo do controle original). `autoteste` (ou o botão
"Testar LED" em Configurações) manda 3 vezes um código NEC conhecido pelo LED e confere se o
receptor recebeu: OK = LED e receptor funcionam. `medir` também mede o GPIO 14: com o receptor
alimentado a saída fica alta (> 1,5 V); perto de 0 V = receptor sem energia ou fora do GPIO 14.

Em 03/12, nas duas ordens de pernas mais comuns (OUT-GND-VCC e GND-VCC-OUT), o GPIO 14 ficou em
~128 mV: receptor sem sinal. Falta conferir a fiação (3V3 fica colado ao EN) e identificar o
componente.

## Ar testado

04/12/2026: Carrier piso-teto inverter (IFPE) responde ao protocolo **COOLIX** (o da Midea, comum
nos Carrier/Springer fabricados no Brasil). Ligar, desligar e mudar a temperatura funcionaram pela
página, com o LED IR tirado de um controle de fita de LED, resistor de ~180 Ω direto no GPIO 4
(sem transistor) e o LED apontado para o painel do ar, perto. O receptor do ar fica no painel oval
no centro da frente. Para mais alcance, falta o circuito com o S9014.

`proto <nome>` na serial escolhe o protocolo direto (ex.: `proto COOLIX`).

## Limites

- O ESP não sabe se o ar ligou de verdade: o botão mostra o último comando enviado.
- Se o controle original for usado, o estado na página fica desatualizado.
- Sem receptor IR, o protocolo é descoberto por tentativa.

## Situação da fiação em 03/12

O comando `pinos` (que agora testa também o pino do IR) não achou nada ligado em nenhum GPIO;
o GPIO 0 sempre aparece por causa do resistor do botão BOOT.
Com o circuito GPIO 4 → resistor → LED IR → GND montado, `medir` deu 3122 mV com pull-up e 128 mV
com pull-down: não passa corrente pelo LED. Conferir a polaridade (perna longa no resistor, perna
curta/lado chanfrado no GND) e se as pernas estão nas fileiras certas da protoboard. Conferir GND comum entre o ESP e a
protoboard, o resistor de 1 kΩ na fileira da base (perna do meio) e em qual pino está o fio.

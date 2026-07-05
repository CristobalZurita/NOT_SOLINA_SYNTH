# Ampliación Solina: 74HC4051, 74HC595 y motores de síntesis

## Hardware requerido

- Arduino Uno o ATmega328P a 16 MHz.
- Un 74HC4051 para ocho controles analógicos multiplexados.
- Un 74HC595 para seleccionar el multiplexor y controlar cuatro indicadores.
- Potenciómetros recomendados de 10 kΩ.
- Una resistencia por LED y condensadores de desacoplo de 100 nF junto a cada CI.
- Etapa MIDI IN con 6N138, diodo y resistencias.
- Filtro de dos polos, MCP6002 y acoplamiento para la salida PWM.
- 74HC14 opcional para proteger/bufferizar el gate.

## Pinout del Arduino

| Pin | Función |
| --- | --- |
| D0/RX | MIDI IN a 31.250 baudios |
| D1/TX | Reservado por la UART |
| D2 | Botón de forma DCO, activo a GND |
| D3 | Botón de forma LFO, activo a GND |
| D4 | SER/DS del 74HC595 |
| D5 | DIP de canal MIDI, bit 8 |
| D6 | DIP de canal MIDI, bit 4 |
| D7 | DIP de canal MIDI, bit 2 |
| D8 | DIP de canal MIDI, bit 1 |
| D9 | SRCLK/SHCP del 74HC595 |
| D10 | Gate de 5 V |
| D11/OC2A | Audio PWM |
| D12 | RCLK/STCP del 74HC595 |
| D13 | Libre |
| A0 | Velocidad del LFO |
| A1 | Período/pitch global |
| A2 | Attack |
| A3 | Release |
| A4 | Común Z del 74HC4051 |
| A5 | Detune |

Los interruptores DIP son activos a GND. El canal es:

```text
canal = 1 + D8×1 + D7×2 + D6×4 + D5×8
```

## Conexión del 74HC595

| Pin DIP | Señal | Conexión |
| --- | --- | --- |
| 1 | Q1 | S1 del 74HC4051 |
| 2 | Q2 | S2 del 74HC4051 |
| 3 | Q3 | LED DCO |
| 4 | Q4 | LED LFO |
| 5 | Q5 | LED de efecto |
| 6 | Q6 | LED de arpegiador |
| 7 | Q7 | Disponible |
| 8 | GND | GND común |
| 9 | Q7' | Sin conectar |
| 10 | /MR | 5 V |
| 11 | SHCP/SRCLK | D9 |
| 12 | STCP/RCLK | D12 |
| 13 | /OE | GND |
| 14 | DS/SER | D4 |
| 15 | Q0 | S0 del 74HC4051 |
| 16 | VCC | 5 V |

Cada LED necesita su resistencia limitadora. Q0-Q2 sólo cambian al activar
el latch, por lo que el 4051 no atraviesa direcciones intermedias visibles.
Usar 1 kΩ por LED reduce la carga total del 74HC595. Colocar 100 nF entre
VCC y GND junto al integrado.

## Conexión del 74HC4051

| Pin DIP | Señal | Conexión |
| --- | --- | --- |
| 1 | X4 | Drive fuzz |
| 2 | X6 | Índice FM |
| 3 | Z común | A4 |
| 4 | X7 | Tempo del arpegiador |
| 5 | X5 | Mezcla ring |
| 6 | INH | GND |
| 7 | VEE | GND |
| 8 | GND | GND común |
| 9 | S2 | Q2 del 74HC595 |
| 10 | S1 | Q1 del 74HC595 |
| 11 | S0 | Q0 del 74HC595 |
| 12 | X3 | Sustain |
| 13 | X0 | Mezcla flanger/chorus |
| 14 | X1 | Profundidad LFO |
| 15 | X2 | Decay |
| 16 | VCC | 5 V |

Los extremos de cada potenciómetro van a 5 V y GND; el cursor va a X0-X7.

| Entrada | Parámetro |
| --- | --- |
| X0 | Mezcla del flanger/chorus |
| X1 | Profundidad del LFO |
| X2 | Decay |
| X3 | Sustain |
| X4 | Drive del fuzz |
| X5 | Mezcla del ring modulator |
| X6 | Índice FM |
| X7 | Tempo interno del arpegiador |

El firmware descarta la primera conversión de A4 después del cambio de canal
y filtra digitalmente los ocho controles. Colocar 100 nF entre VCC y GND del
4051; no colocar condensadores grandes en Z porque ralentizan el barrido.

## Audio, MIDI y gate

- D11 entrega PWM de 0-5 V a 62,5 kHz. Un filtro práctico es
  `D11 -> 1 kΩ -> nodo A -> 1 kΩ -> nodo B`, con 10 nF desde cada nodo a GND.
  Llevar el nodo B a un buffer de ganancia unitaria, por ejemplo medio
  MCP6002: pin 8 a 5 V, pin 4 a GND, nodo B a pin 3, y unir salida pin 1 con
  entrada inversora pin 2. Desde pin 1 usar un condensador de 10 µF en serie
  con la salida de línea. El positivo del electrolítico queda hacia el
  operacional; colocar 100 kΩ entre el lado de línea y GND. Nunca conectar un
  altavoz directamente.
- Para MIDI DIN puede usarse un 6N138: DIN pin 4 -> 220 Ω -> pin 2 del 6N138;
  pin 3 del 6N138 -> DIN pin 5; 1N4148 antiparalelo, cátodo a pin 2 y ánodo a
  pin 3. En el
  lado lógico: pin 8 a 5 V, pin 5 a GND, pin 6 a D0 y a 5 V mediante 4,7 kΩ,
  pin 7 a GND mediante 10 kΩ. Pines 1 y 4 sin conectar. DIN pin 2 va a
  blindaje/chasis, no al GND lógico. Verificar la numeración desde la vista
  indicada por el fabricante del conector. Detener el tráfico MIDI durante la
  carga por USB para que la actividad en D0 no interfiera con el bootloader.
- D10 entrega gate lógico de 5 V. Para aislarlo puede pasar por dos inversores
  consecutivos de un 74HC14 alimentado a 5 V y una resistencia serie de 1 kΩ
  en el conector. Usar un traductor/transistor apropiado si el equipo externo
  exige otra tensión; no aplicar tensión externa directamente a D10.
- Todas las placas comparten GND salvo el aislamiento previsto en MIDI IN.
- Colocar 100 nF junto a cada integrado y al menos 10 µF cerca de la entrada
  de alimentación de la placa.

## Motores de síntesis

### DCO

El botón D2 recorre:

1. Motor Solina original.
2. Seno.
3. Triángulo.
4. Cuadrada.
5. Sierra.
6. Sierra inversa.
7. Sample & Hold.
8. FM de dos operadores.

Los modos convencionales conservan cuatro voces y dos osciladores por voz.
Las formas triángulo, cuadrada y sierras usan siete bancos limitados en banda.
El modo FM ofrece dos voces, cada una con carrier y modulador independientes.
Esta limitación deja margen temporal para flanger, ring y fuzz simultáneos.
Las notas que exceden Nyquist se pliegan por octavas en lugar de quedar mudas.
Cuando no quedan voces libres, el reemplazo rota entre todas las voces en vez
de cortar siempre la voz 1.

### FM

Cada voz FM dispone de:

- Carrier senoidal.
- Modulador senoidal con relación musical seleccionable.
- Índice FM de 0 a 255.
- Feedback de 0 a 127.
- Algoritmo FM, aditivo o multiplicación tipo ring.

Las relaciones disponibles son 0,25; 0,5; 1; 1,5; 2; 2,5; 3; 4; 5; 6; 7; 8;
9; 12; 15 y 16. El índice controla desviación en FM, nivel del modulador en
aditivo y mezcla carrier/ring en el tercer algoritmo. El segundo oscilador de
cada voz se convierte en modulador; detune no se aplica dentro del modo FM.
Cuando una relación alta supera Nyquist, el modulador se desplaza por octavas:
se conserva actividad y clase tonal, pero no la relación absoluta original.

Para garantizar el tiempo de ejecución del ISR, cada motor tiene un período
mínimo seguro. Cerca del extremo agudo de A1, parte del semiciclo ascendente
del vibrato puede quedar limitado; al mover A1 ligeramente hacia grave vuelve
a estar disponible.

### ADSR

La envolvente es global/parafónica, no una envolvente independiente por voz:

```text
IDLE -> ATTACK -> DECAY -> SUSTAIN -> RELEASE -> IDLE
```

A2 controla Attack, X2 Decay, X3 Sustain y A3 Release. Se actualiza a
976,56 Hz y responde a velocity. Se ofrecen tres modos de retrigger: legato,
retrigger desde el nivel actual y reinicio desde cero. El tiempo máximo
aproximado de Attack o Release es 4,2 s; el extremo rápido es inmediato.

### Fuzz

X4 controla drive. Hay tres algoritmos:

- Hard clipping.
- Foldback.
- Bitcrusher.

La mezcla wet/dry se controla por MIDI. Drive igual a cero evita el
procesamiento.

### Ring modulator

X5 controla wet/dry. El modulador es senoidal y su frecuencia se selecciona
como una nota MIDI mediante CC. Mezcla igual a cero evita el procesamiento.

### Arpegiador

Modos disponibles:

- Off.
- Up.
- Down.
- Up/Down.
- Random.

Admite hasta 16 notas de entrada, de una a cuatro octavas, gate variable y seis
divisiones. Al recibir MIDI Clock usa el reloj externo; tras 500 ms sin clock
vuelve al tempo interno de X7. MIDI Start reinicia la secuencia, MIDI Stop la
silencia hasta Start/Continue o una nueva interpretación manual. Sustain
conserva las teclas de entrada sin dejar pegado el gate interno de cada paso.

## Control MIDI CC

| CC | Parámetro | Valores |
| --- | --- | --- |
| 1 | Profundidad LFO/mod wheel | 0-127 |
| 14 | Forma DCO | 0-7 |
| 15 | Forma LFO | 0-5 |
| 16 | Relación FM | 16 relaciones musicales |
| 17 | Feedback FM | 0-127 |
| 18 | Algoritmo FM | FM, aditivo, ring |
| 19 | Tipo de fuzz | hard, foldback, bitcrusher |
| 20 | Drive fuzz | 0-127 |
| 21 | Mezcla fuzz | 0-127 |
| 22 | Nota del ring modulator | Nota MIDI 0-127 |
| 23 | Mezcla ring | 0-127 |
| 24 | Decay | 0-127 |
| 25 | Sustain | 0-127 |
| 26 | Modo arpegiador | off, up, down, up/down, random |
| 27 | División arpegiador | 1/2, 1/4, 1/8, 1/16, 1/32, tresillo |
| 28 | Gate arpegiador | 1-127 |
| 29 | Octavas arpegiador | 1-4 |
| 30 | Retrigger ADSR | legato, actual, desde cero |
| 31 | Índice FM | 0-127 |
| 64 | Pedal sustain | 0-63 off, 64-127 on |
| 120 | All Sound Off | Silencio inmediato |
| 121 | Reset All Controllers | Valores iniciales |
| 123 | All Notes Off | Note Off global; sustain tiene prioridad |

Pitch Bend funciona en ±2 semitonos. Note On velocity controla el nivel de la
envolvente. Después de recibir CC 1, 20, 23, 24, 25 o 31, ese parámetro queda
bajo control MIDI para que el barrido del 4051 no lo sobrescriba. CC 121 libera
esas prioridades y devuelve el control a los potenciómetros sin alterar
temporalmente A1, Attack, Release, detune o flanger. Active Sensing
silencia y limpia las notas si, después de activarse, la conexión MIDI queda
sin actividad durante aproximadamente 300 ms.

## Ajuste y capacidad

- A1 modifica el período completo del motor de audio y, por tanto, el pitch
  global. La afinación nominal está cerca de ADC 759, aproximadamente el 74 %
  del recorrido desde GND hacia 5 V. El firmware interpola todo el recorrido
  hasta el período mínimo seguro: ADC 0 alcanza aproximadamente +8,5 semitonos
  en DCO original/FM y +6,8 semitonos en tablas/S&H; ADC 1023 llega a unos
  −2,8 semitonos.
- A0 controla la velocidad del LFO; X1 controla su profundidad. El vibrato es
  bipolar y queda centrado alrededor de la afinación de A1.
- Cuatro voces están disponibles en DCO original/tablas/S&H y dos en FM.
- El firmware verificado ocupa 23.566 bytes de flash y 847 bytes de SRAM,
  antes del consumo dinámico de pila.

## Verificación de software

```text
pio run -e uno
python tools/verify_isr_timing.py
pio test -e native
pio check -e uno --skip-packages
```

Las 17 pruebas nativas cubren Nyquist y ratios FM, compensación DC, Pitch Bend,
recorrido de A1, notas repetidas, sustain, All Notes Off, voice stealing y
estado del arpegiador, además de las transiciones y velocity del ADSR. El
verificador ejecuta las rutas más costosas del ISR en el
simulador AVR, con flanger, ring y bitcrusher activos:

| Motor | Ciclos medidos | Presupuesto | Margen |
| --- | ---: | ---: | ---: |
| Original | 776 | 928 | 152 |
| Tablas | 829 | 1024 | 195 |
| Sample & Hold | 831 | 1024 | 193 |
| FM ring | 720 | 928 | 208 |

El margen mínimo exigido por CI es 128 ciclos. La prueba final de ruido,
niveles y forma de onda debe hacerse sobre el Arduino Uno real.

### Lista de prueba en hardware

1. Confirmar 5 V, GND y ausencia de cortos antes de insertar los integrados.
2. Verificar en D11 PWM a 62,5 kHz y aproximadamente 2,5 V en reposo antes del
   condensador de salida.
3. Probar los 16 canales DIP, Note On/Off repetidos, velocity, Pitch Bend,
   sustain, CC123 y el timeout de Active Sensing.
4. Recorrer las ocho formas DCO y las seis formas LFO en A1 mínimo, nominal y
   máximo; no deben aparecer bloqueos ni pérdida sostenida de muestras.
5. Activar simultáneamente flanger, ring y cada fuzz; repetir en FM ring con
   feedback e índice máximos.
6. Probar arpegiador interno y MIDI Clock, incluyendo Stop, Continue y pérdida
   del reloj externo.
7. Medir gate D10 y salida de línea con osciloscopio antes de conectar equipos
   externos.

## Restricciones

- Timer0 está dedicado al control; `millis()`, `micros()` y `delay()` no deben
  utilizarse.
- Timer1 ejecuta el motor de audio.
- Timer2 produce PWM en D11.
- El flanger/chorus usa una línea de retardo de 256 muestras; no es un phaser
  de etapas all-pass.
- El vibrato y A1 cambian el período de Timer1, de modo que también varían
  ligeramente el tiempo de los efectos que se ejecutan en el ISR de audio.
- La salida D11 no puede alimentar directamente un altavoz.
- Gate D10 es de 5 V y necesita adaptación para equipos que requieran más
  tensión.
- La comprobación final de ruido, aliasing y estabilidad requiere un Uno real,
  entrada MIDI, osciloscopio o analizador de audio y la etapa de salida.

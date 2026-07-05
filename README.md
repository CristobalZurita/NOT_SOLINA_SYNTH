# Solina AVR

Sintetizador MIDI para Arduino Uno/ATmega328P con 74HC4051 y 74HC595.

## Características

- Cuatro voces y dos osciladores por voz en DCO original, seno, triángulo,
  cuadrada, sierras y Sample & Hold.
- FM de dos operadores y dos voces, con 16 ratios, feedback y algoritmos FM,
  aditivo y ring.
- ADSR parafónico con velocity, tres modos de retrigger y pedal sustain.
- Flanger/chorus, ring modulator y fuzz hard, foldback o bitcrusher.
- Arpegiador de 16 notas: up, down, up/down y random; reloj interno o MIDI.
- Pitch Bend ±2 semitonos, MIDI Clock/Start/Stop/Continue y Active Sensing.
- Ocho potenciómetros adicionales mediante 74HC4051 y cuatro indicadores
  controlados por 74HC595.

## Compilar y verificar

```sh
pio run -e uno
python tools/verify_isr_timing.py
pio test -e native
pio check -e uno --skip-packages
```

El pinout completo, conexiones, CC MIDI, ajuste y lista de prueba están en
[HARDWARE_EXPANSION.md](HARDWARE_EXPANSION.md).

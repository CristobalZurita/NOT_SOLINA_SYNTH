#include <MIDI.h>
#ifndef sbi
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))
#endif
const unsigned char PS_2 = (1 << ADPS0);
const unsigned char PS_4 = (1 << ADPS1);
const unsigned char PS_8 = (1 << ADPS1) | (1 << ADPS0);
const unsigned char PS_16 = (1 << ADPS2);
const unsigned char PS_32 = (1 << ADPS2) | (1 << ADPS0);
const unsigned char PS_64 = (1 << ADPS2) | (1 << ADPS1);
const unsigned char PS_128 = (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
uint32_t NOTES[12] = {208065 >> 2, 220472 >> 2, 233516 >> 2, 247514 >> 2, 262149 >> 2, 277738 >> 2,
                      294281 >> 2, 311779 >> 2, 330390 >> 2, 349956 >> 2, 370794 >> 2, 392746 >> 2
};
const uint8_t ATTrates[32] = {
  1, 2, 3, 4, 5, 8, 12, 20, 32, 37, 43, 51, 64, 85, 128, 255, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
const uint8_t RELrates[32] = {
    1, 9, 17, 26, 34, 42, 50, 58,
    67, 75, 83, 91, 99, 108, 116, 124,
    132, 140, 148, 157, 165, 173, 181, 189,
    198, 206, 214, 222, 230, 239, 247, 255
};
const uint8_t sinetable[256] PROGMEM = {
  127, 130, 133, 136, 139, 143, 146, 149, 152, 155, 158, 161, 164, 167, 170, 173, 176, 178,
  181, 184, 187, 190, 192, 195, 198, 200, 203, 205, 208, 210, 212, 215, 217, 219, 221,
  223, 225, 227, 229, 231, 233, 234, 236, 238, 239, 240,
  242, 243, 244, 245, 247, 248, 249, 249, 250, 251, 252, 252, 253, 253, 253, 254, 254, 254,
  254, 254, 254, 254, 253, 253, 253, 252, 252, 251, 250, 249, 249, 248, 247, 245, 244,
  243, 242, 240, 239, 238, 236, 234, 233, 231, 229, 227, 225, 223,
  221, 219, 217, 215, 212, 210, 208, 205, 203, 200, 198, 195, 192, 190, 187, 184, 181, 178,
  176, 173, 170, 167, 164, 161, 158, 155, 152, 149, 146, 143, 139, 136, 133, 130, 127,
  124, 121, 118, 115, 111, 108, 105, 102, 99, 96, 93, 90, 87, 84, 81, 78,
  76, 73, 70, 67, 64, 62, 59, 56, 54, 51, 49, 46, 44, 42, 39, 37, 35, 33, 31, 29, 27, 25, 23, 21,
  20, 18, 16, 15, 14, 12, 11, 10, 9, 7, 6, 5, 5, 4, 3, 2, 2, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1,
  2, 2, 3, 4, 5, 5, 6, 7, 9, 10, 11, 12, 14, 15, 16, 18, 20, 21, 23, 25, 27, 29, 31,
  33, 35, 37, 39, 42, 44, 46, 49, 51, 54, 56, 59, 62, 64, 67, 70, 73, 76, 78, 81, 84, 87, 90, 93,
  96, 99, 102, 105, 108, 111, 115, 118, 121, 124
};
volatile uint8_t waveformType = 0; // 0=sine, 1=triangle, 2=square, 3=saw, 4=revsaw, 5=s&h
volatile uint8_t prevButtonState = HIGH;
unsigned long lastButtonPress = 0;
#define DEBOUNCE_TIME 10 // ms
volatile uint8_t sampleHoldValue = 127;
volatile uint8_t lfocounter;
volatile uint8_t lfocounter2;
volatile uint16_t lfoval;
volatile uint16_t lfoval2;
volatile uint8_t GATED = 1;
uint8_t OSCNOTES[4];
int16_t volume = 0;
uint8_t envcnt = 10;
uint32_t FREQ[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
volatile uint32_t DETUNE = 0;
volatile uint16_t LFO = 1;
volatile uint8_t CUTOFF = 200;
volatile uint8_t VCA = 255;
volatile uint8_t ATTACK = 1;
volatile uint8_t RELEASE = 1;
volatile uint8_t ENVELOPE = 0;
volatile uint8_t TRIG = 0;
volatile int16_t MOD;
volatile int16_t BENDoffset;
volatile uint32_t olddetune;
uint32_t DCOPH[16];
uint8_t integrators[16];
uint8_t delayline[256];
volatile uint8_t writepointer;
volatile uint8_t PHASERMIX;
uint8_t DCO;
int16_t ENV;
volatile uint8_t dcoWaveformType = 0; // 0=sine, 1=triangle, 2=square, 3=saw, 4=revsaw, 5=s&h
volatile uint8_t prevButtonStateDCO = HIGH;
unsigned long lastButtonPressDCO = 0;
volatile bool ledSequenceActiveDCO = false;
volatile uint8_t ledSequenceTotalBlinksDCO = 0;
volatile uint8_t ledSequenceCountDCO = 0;
unsigned long ledSequenceLastTimeDCO = 0;
volatile uint8_t dcoCounter[8] = {0}; // Contadores individuales para cada oscilador
volatile uint8_t dcoSHValues[8] = {127, 127, 127, 127, 127, 127, 127, 127}; // Valores S&H
volatile unsigned long lastClockTime = 0;
volatile uint8_t clockCounter = 0;
volatile uint16_t currentBPM = 120; // BPM predeterminado
volatile bool tempoLedState = false;
volatile
uint8_t noteVelocities[128] = {0}; // Array para almacenar velocidades de notas
unsigned long lastStopTime = 0;    // Para detectar STOPs múltiples
uint8_t stopCounter = 0;           // Contador de mensajes STOP
volatile bool modeJustChanged = false;
// Variables nuevas para la ventana de tiempo
unsigned long firstButtonPressTime = 0;
bool waitingForSecondButton = false;
uint8_t firstButtonType = 0; // 0=ninguno, 1=DCO, 2=LFO
const unsigned long DUAL_PRESS_WINDOW = 100; // 100ms para presionar el segundo botón
volatile bool tempoIndicationMode = false; // true = mostrar tempo, false = mostrar forma de onda
unsigned long bothButtonsPressStart = 0; // Para rastrear cuando ambos botones están presionados
bool bothButtonsPressed = false; // Estado de ambos botones presionados
const unsigned long LONG_PRESS_TIME = 2000; // 2 segundos para cambiar de modo

/* DIP Switch Setting = Channel (1=ON, 0=OFF)
    0000 = 1   0001 = 2   0010 = 3   0011 = 4
    0100 = 5   0101 = 6   0110 = 7   0111 = 8
    1000 = 9   1001 = 10  1010 = 11  1011 = 12
    1100 = 13  1101 = 14  1110 = 15  1111 = 16
DIP Switch Pins */
#define DIP_SW1 5
#define DIP_SW2 6
#define DIP_SW3 7
#define DIP_SW4 8
MIDI_CREATE_DEFAULT_INSTANCE();
byte MIDI_CHANNEL = 0;
volatile bool ledSequenceActive = false;
volatile uint8_t ledSequenceTotalBlinks = 0; // número de ciclos (parpadeos)
volatile uint8_t ledSequenceCount = 0;        // contador de ciclos completados
unsigned long ledSequenceLastTime = 0;
const uint16_t LED_SEQUENCE_INTERVAL = 10;  // Intervalo entre toggles (en ms)
// ------------------------------------------------------------------
void setup() {
  // PWM and GATE outputs
  pinMode(11, OUTPUT);
  pinMode(10, OUTPUT);
  pinMode(2, INPUT_PULLUP); // D2 as button input with pull-up
  pinMode(12, OUTPUT);      // D12 como salida (indicator LED)
  pinMode(3, INPUT_PULLUP);
  pinMode(13, OUTPUT);
  digitalWrite(13, HIGH);
  delay(100);
  digitalWrite(13, LOW);
  cli();
  TCCR1B = (TCCR1B & ~_BV(WGM13)) | _BV(WGM12);
  TCCR1A = TCCR1A & ~(_BV(WGM11) | _BV(WGM10));
  TCCR1B = (TCCR1B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  OCR1A = 758;
  TIMSK1 |= _BV(OCIE1A);
  TCCR0A = 0;
  TCCR0B = 0;
  TCNT0 = 0;
  OCR0A = 255;
  TCCR0A |= (1 << WGM01);
  TCCR0B |= (1 << CS02) | (0 << CS01) | (1 << CS00);
  TIMSK0 |= (1 << OCIE0A);
  sei();
  UBRR0H = ((F_CPU / 16 + 31250 / 2) / 31250 - 1) >> 8;
  UBRR0L = ((F_CPU / 16 + 31250 / 2) / 31250 - 1);
  UCSR0C |= (1 << UCSZ01) | (1 << UCSZ00);
  UCSR0B |= _BV(RXEN0);
  UCSR0B |= _BV(RXCIE0);
  ASSR &= ~(_BV(EXCLK) | _BV(AS2));
  TCCR2A |= _BV(WGM21) | _BV(WGM20);
  TCCR2B &= ~_BV(WGM22);
  TCCR2A = (TCCR2A | _BV(COM2A1)) & ~_BV(COM2A0);
  TCCR2A &= ~(_BV(COM2B1) | _BV(COM2B0));
  TCCR2B = (TCCR2B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  OCR2A = 128;
  // Configuración del ADC
  BENDoffset = analogRead(5);
  ADCSRA &= ~PS_128;
  ADCSRA |= PS_128;
  ADMUX = 69;
  sbi(ADCSRA, ADSC);
  // DIP Switch para canal MIDI
  pinMode(DIP_SW1, INPUT_PULLUP);
  pinMode(DIP_SW2, INPUT_PULLUP);
  pinMode(DIP_SW3, INPUT_PULLUP);
  pinMode(DIP_SW4, INPUT_PULLUP);
  MIDI_CHANNEL = ReadDipSwitch();
  MIDI.begin(MIDI_CHANNEL);
  MIDI.setThruFilterMode(midi::Thru::Off);
  MIDI.setHandleNoteOff(midiNoteOffHandler);
  MIDI.setHandleNoteOn(midiNoteOnHandler);
  MIDI.setHandleControlChange(handleControlChange);
  MIDI.setHandleStop(handleStop);
  MIDI.setHandleSystemReset(handleSystemReset);
  MIDI.setHandleClock(handleClock); // Añadir handler para Clock MIDI
}

void loop() {
  int8_t MUX = 3;
  while (1) {
    digitalWrite(10, TRIG);

    // Leer estados de botones
    uint8_t buttonStateDCO = digitalRead(2);
    uint8_t buttonState = digitalRead(3);
    unsigned long currentTime = millis();
    
    // ===== INICIO DE LA SECCIÓN MODIFICADA =====
    // Detección mejorada de pulsación de botones
    // Si cualquiera de los botones se presiona, iniciar ventana de tiempo
    if ((buttonStateDCO == LOW && prevButtonStateDCO == HIGH) || 
        (buttonState == LOW && prevButtonState == HIGH)) {
        
        // Si no estamos ya en una ventana de detección
        if (!waitingForSecondButton) {
            firstButtonPressTime = currentTime;
            waitingForSecondButton = true;
            // Recordar qué botón se presionó primero
            firstButtonType = (buttonStateDCO == LOW) ? 1 : 2;
        }
    }
    
    // Si estamos en ventana de tiempo y ambos botones están presionados
    if (waitingForSecondButton && buttonStateDCO == LOW && buttonState == LOW) {
        // Verificar si está dentro de la ventana de tiempo permitida
        if ((currentTime - firstButtonPressTime) <= DUAL_PRESS_WINDOW) {
            // Registrar que ambos botones están presionados
            if (!bothButtonsPressed) {
                bothButtonsPressed = true;
                bothButtonsPressStart = currentTime;
            }
        }
    }
    
    // Si ambos botones están presionados, verificar el tiempo
    if (bothButtonsPressed) {
        // Verificar si ha pasado el tiempo requerido para cambio de modo (2 segundos)
        if ((currentTime - bothButtonsPressStart) >= LONG_PRESS_TIME) {
            // Cambiar modo
            tempoIndicationMode = !tempoIndicationMode;
            
            // Indicación visual de cambio de modo
            for (int i = 0; i < 3; i++) {
                digitalWrite(12, HIGH);
                digitalWrite(13, HIGH);
                delay(100);
                digitalWrite(12, LOW);
                digitalWrite(13, LOW);
                delay(100);
            }
            
            // Reiniciar flags
            bothButtonsPressed = false;
            waitingForSecondButton = false;
        }
    }
    
    // Si se soltó algún botón mientras estábamos esperando
    if ((buttonStateDCO == HIGH || buttonState == HIGH) && 
        (bothButtonsPressed || waitingForSecondButton)) {
        // Reiniciar detección
        bothButtonsPressed = false;
        waitingForSecondButton = false;
    }
    
    // Reiniciar la ventana de tiempo si ha pasado demasiado tiempo
    if (waitingForSecondButton && (currentTime - firstButtonPressTime > DUAL_PRESS_WINDOW)) {
        waitingForSecondButton = false;
    }
    // ===== FIN DE LA SECCIÓN MODIFICADA =====
    
    // Gestión de los modos
    if (tempoIndicationMode) {
      // MODO TEMPO - Parpadeo sincronizado
      if (currentTime - lastClockTime > 150) {
        lastClockTime = currentTime;
        tempoLedState = !tempoLedState;
        digitalWrite(12, tempoLedState);
        digitalWrite(13, tempoLedState);
      }
    } else {
      // MODO FORMA - Botones para cambiar formas de onda
      
      // Botón DCO (D2) - solo procesar si no estamos en detección de pulsación dual
      if (!waitingForSecondButton && !bothButtonsPressed && 
          buttonStateDCO == LOW && prevButtonStateDCO == HIGH) {
        if (currentTime - lastButtonPressDCO > DEBOUNCE_TIME) {
          lastButtonPressDCO = currentTime;
          dcoWaveformType = (dcoWaveformType + 1) % 6;
          
          // Iniciar secuencia de parpadeo
          ledSequenceActiveDCO = true;
          ledSequenceTotalBlinksDCO = dcoWaveformType + 1;
          ledSequenceCountDCO = 0;
          ledSequenceLastTimeDCO = currentTime;
          digitalWrite(12, HIGH);
        }
      }
      
      // Botón LFO (D3) - solo procesar si no estamos en detección de pulsación dual
      if (!waitingForSecondButton && !bothButtonsPressed && 
          buttonState == LOW && prevButtonState == HIGH) {
        if (currentTime - lastButtonPress > DEBOUNCE_TIME) {
          lastButtonPress = currentTime;
          waveformType = (waveformType + 1) % 6;
          
          // Iniciar secuencia de parpadeo
          ledSequenceActive = true;
          ledSequenceTotalBlinks = waveformType + 1;
          ledSequenceCount = 0;
          ledSequenceLastTime = currentTime;
          digitalWrite(13, HIGH);
        }
      }
      
      // Gestionar secuencias de parpadeo
      // DCO (LED 12)
      if (ledSequenceActiveDCO) {
        if (currentTime - ledSequenceLastTimeDCO >= LED_SEQUENCE_INTERVAL) {
          digitalWrite(12, !digitalRead(12));
          ledSequenceLastTimeDCO = currentTime;
          
          if (digitalRead(12) == LOW) {
            ledSequenceCountDCO++;
            if (ledSequenceCountDCO >= ledSequenceTotalBlinksDCO) {
              ledSequenceActiveDCO = false;
              digitalWrite(12, LOW);
            }
          }
        }
      }
      
      // LFO (LED 13)
      if (ledSequenceActive) {
        if (currentTime - ledSequenceLastTime >= LED_SEQUENCE_INTERVAL) {
          digitalWrite(13, !digitalRead(13));
          ledSequenceLastTime = currentTime;
          
          if (digitalRead(13) == LOW) {
            ledSequenceCount++;
            if (ledSequenceCount >= ledSequenceTotalBlinks) {
              ledSequenceActive = false;
              digitalWrite(13, LOW);
            }
          }
        }
      }
    }
    
    // Actualizar estado previo de botones
    prevButtonStateDCO = buttonStateDCO;
    prevButtonState = buttonState;
    
    // ... resto del código ...
    
    // Procesamiento ADC
    while (bit_is_set(ADCSRA, ADSC)); // Esperar fin de conversión
    
    // Procesar valor según canal MUX
    if (MUX == 2) ATTACK = ATTrates[((ADCL + (ADCH << 8)) >> 5)]; // A2 para ATTACK
    if (MUX == 3) RELEASE = RELrates[((ADCL + (ADCH << 8)) >> 5)]; // A3 para RELEASE
    if (MUX == 4) PHASERMIX = ((ADCL + (ADCH << 8)) >> 2) * 10; // A4 para PHASERMIX
    if (MUX == 5) {
      DETUNE = ((ADCL + (ADCH << 8)) >> 3);
      MOD = ((ADCL + (ADCH << 8)) >> 2) + 10; // A5 para DETUNE y MOD
    }
    
    // Lecturas adicionales
    if (MUX == 4) LFO = analogRead(A0) * 0.15 + 1; // A0 para LFO RATE
    OCR1A += analogRead(A1) * 15; // A1 independiente del ciclo MUX
    
    if (RELEASE == 255) GATED = 0;
    if (RELEASE != 255) GATED = 1;
    
    if (DETUNE != olddetune) {
      olddetune = DETUNE;
      for (uint8_t i = 0; i < 4; i++) {
        if (FREQ[i << 1]) {
          FREQ[(i << 1) | 1] = FREQ[i << 1] + (((FREQ[i << 1] / 50) >> 0) * DETUNE / 127);
        }
      }
    }
    
    // Avanzar al siguiente canal MUX
    MUX++;
    if (MUX > 5) MUX = 2;
    ADMUX = 64 | MUX;
    sbi(ADCSRA, ADSC); // Iniciar siguiente conversión
  }
}
// Función para manejar mensajes MIDI Clock
void handleClock() {
  // MIDI envía 24 clocks por cada negra (quarter note)
  clockCounter++;
  
  // Actualizar estado de LEDs cada negra (cada 24 mensajes de clock)
  if (clockCounter >= 24) {
    clockCounter = 0;
    lastClockTime = millis();
    
    // Si estamos en modo tempo y no hay secuencias activas
    if (tempoIndicationMode && !ledSequenceActive && !ledSequenceActiveDCO) {
      tempoLedState = !tempoLedState;
      digitalWrite(13, tempoLedState);
      digitalWrite(12, tempoLedState);
    }
  }
}

ISR(TIMER1_COMPA_vect) {
  MIDI.read();
  DCO = 0;
  
  for (uint8_t i = 0; i < 8; i++) {
    if (integrators[i]) integrators[i]--;
    DCOPH[i] += FREQ[i];
    
    if (DCOPH[i] & 0x800000) {
      DCOPH[i] &= 0x7FFFFF;
      
      // Valor base del integrador
      uint8_t baseValue = 28;
      
      // Modificar según la forma de onda, pero de manera más sutil
      switch(dcoWaveformType) {
        case 0: // Sine - comportamiento original
          integrators[i] = baseValue;
          break;
        
        case 1: // Triangle - pequeña variación según fase
          if ((DCOPH[i] & 0x400000) == 0)
            integrators[i] = baseValue + 4;
          else
            integrators[i] = baseValue - 4;
          break;
          
        case 2: // Square - alternar entre dos valores
          integrators[i] = ((DCOPH[i] >> 20) & 1) ? baseValue + 10 : baseValue - 10;
          break;
          
        case 3: // Saw - modificación gradual
          integrators[i] = baseValue - 8 + ((DCOPH[i] >> 19) & 0xF);
          break;
          
        case 4: // Reverse Saw
          integrators[i] = baseValue + 8 - ((DCOPH[i] >> 19) & 0xF);
          break;
          
        case 5: // Sample & Hold - usar un valor seudo-aleatorio pero estable
          static uint8_t randVal = 123;
          if ((DCOPH[i] & 0x780000) == 0) { // Cambiar valor ocasionalmente
            randVal = (randVal * 17 + 111) & 0xFF;
          }
          integrators[i] = baseValue - 8 + (randVal & 0xF);
          break;
      }
    }
    DCO += integrators[i];
  }
  
  writepointer++;
  delayline[writepointer] = DCO;
  DCO += (delayline[(writepointer - lfoval2) & 255] * PHASERMIX) >> 8;
  
  #define M(MX, MX1, MX2) \
    asm volatile ( \
      "clr r26 \n\t" \
      "mulsu %B1, %A2 \n\t" \
      "movw %A0, r0 \n\t" \
      "mul %A1, %A2 \n\t" \
      "add %A0, r1 \n\t" \
      "adc %B0, r26 \n\t" \
      "clr r1 \n\t" \
      : \
      "=&r" (MX) \
      : \
      "a" (MX1), \
      "a" (MX2) \
      : \
      "r26" \
    )
  
  if ((ATTACK == 255) && (TRIG == 1)) VCA = 255;
  if (!(envcnt--)) {
    envcnt = 20;
    if (VCA < volume) VCA++;
    if (VCA > volume) VCA--;
  }
  M(ENV, (int16_t)DCO, VCA);
  OCR2A = ENV;
  OCR1A = 758 - lfoval;
}

ISR(TIMER0_COMPA_vect) {
  lfocounter += LFO;
  lfocounter2++;
  uint8_t currentWaveType = waveformType;
  switch(currentWaveType) {
    case 0:
      lfoval = (pgm_read_byte_near(sinetable + lfocounter) * MOD) >> 10;
      lfoval2 = pgm_read_byte_near(sinetable + lfocounter2);
      break;
    case 1:
      if (lfocounter < 128) {
        lfoval = ((lfocounter * 2) * MOD) >> 10;
      } else {
        lfoval = (((255 - lfocounter) * 2) * MOD) >> 10;
      }
      if (lfocounter2 < 128) {
        lfoval2 = lfocounter2 * 2;
      } else {
        lfoval2 = (255 - lfocounter2) * 2;
      }
      break;
    case 2:
      lfoval = ((lfocounter < 128) ? 0 : 255) * MOD >> 10;
      lfoval2 = (lfocounter2 < 128) ? 0 : 255;
      break;
    case 3:
      lfoval = (lfocounter * MOD) >> 10;
      lfoval2 = lfocounter2;
      break;
    case 4:
      lfoval = ((255 - lfocounter) * MOD) >> 10;
      lfoval2 = 255 - lfocounter2;
      break;
      case 5:
      static uint16_t shCounter16 = 0;
      shCounter16 += LFO;
      // Generamos un nuevo valor solo cuando los 8 bits superiores cambian
      if ((shCounter16 & 0xFF00) != ((shCounter16 - LFO) & 0xFF00)) {
        sampleHoldValue = (sampleHoldValue * 13 + (shCounter16 & 0xFF)) & 0xFF;
        lfoval2 = (lfoval2 * 17 + (shCounter16 >> 8)) & 0xFF;
      }
      lfoval = (sampleHoldValue * MOD) >> 10;
      break;
  }
  if ((TRIG == 1) && (volume < 255)) {
    volume += ATTACK;
    if (volume > 255) volume = 255;
  }
  if ((TRIG == 0) && (volume > 0)) {
    volume -= RELEASE;
    if (volume < 0) volume = 0;
  }
}

void midiNoteOnHandler(byte channel, byte note, byte velocity) {
  // Guardar la velocidad para esta nota
  noteVelocities[note] = velocity;
  
  // Velocidad 0 se maneja como noteOff según estándar MIDI
  if (velocity == 0) {
    midiNoteOffHandler(channel, note, 0);
    return;
  }
  
  // Escalar la velocidad MIDI (1-127) al rango de volumen (1-255)
  byte scaledVel = map(velocity, 1, 127, 1, 255);
  
  // Llamar al handler con la velocidad escalada
  handleMIDINOTE(0x90, note, scaledVel);
}

// Manejador de Note Off se mantiene igual
void midiNoteOffHandler(byte channel, byte note, byte velocity) {
  handleMIDINOTE(0x80, note, 0);
  // Limpiar la velocidad guardada
  noteVelocities[note] = 0;
}

uint32_t MIDI2FREQ(byte note) {
  uint8_t key = note % 12;
  if (note < 36) return (NOTES[key] >> (1 + (35 - note) / 12));
  if (note > 47) return (NOTES[key] << ((note - 36) / 12));
  return NOTES[key];
}

void handleMIDINOTE(uint8_t message, uint8_t note, uint8_t vel) {
  uint8_t i;
  uint32_t freq;
  if ((!vel) && (message == 0x90)) message = 0x80;
  if (message == 0x80) {
    for (i = 0; i < 4; i++) {
      if (OSCNOTES[i] == note) {
        if (!GATED) {
          FREQ[i << 1] = 0;
          FREQ[(i << 1) | 1] = 0;
        }
        OSCNOTES[i] = 0;
      }
    }
    if (!(OSCNOTES[0] | OSCNOTES[1] | OSCNOTES[2] | OSCNOTES[3])) TRIG = 0;
    return;
  }
  if (message == 0x90) {
    if (!TRIG) {
      TRIG = 1;
      // Usar la velocidad recibida para el volumen inicial
      volume = vel;  // vel es el valor escalado de velocidad (1-255)
    }
    i = 0;
    while (i < 4) {
      if (!OSCNOTES[i]) {
        freq = MIDI2FREQ(note);
        FREQ[i << 1] = freq;
        FREQ[(i << 1) | 1] = FREQ[i << 1] + (((FREQ[i << 1] / 50) >> 0) * DETUNE / 127);
        OSCNOTES[i] = note;
        if (!TRIG) {
          TRIG = 1;
          // Usar la velocidad para modular el volumen inicial
          volume = vel;
        }
        return;
      }
      i++;
    }
  }
}

void handleControlChange(byte channel, byte control, byte value) {
  // Control 123 = All Notes Off
  if (control == 123) {
    allNotesOff();
  }
}

// Función para apagar todas las notas
void allNotesOff() {
  for (uint8_t i = 0; i < 4; i++) {
    FREQ[i << 1] = 0;
    FREQ[(i << 1) | 1] = 0;
    OSCNOTES[i] = 0;
  }
  TRIG = 0;
  volume = 0;
  VCA = 0;
}

// Manejador para mensaje STOP
void handleStop() {
  unsigned long currentTime = millis();
  // Si recibimos otro STOP dentro de 500ms, considerar ALL NOTES OFF
  if (currentTime - lastStopTime < 500) {
    stopCounter++;
    if (stopCounter >= 2) {
      // Múltiples STOPs rápidos - ejecutar ALL NOTES OFF
      allNotesOff();
      stopCounter = 0;
    }
  } else {
    stopCounter = 1;
  }
  lastStopTime = currentTime;
}

// Manejador para mensaje de System Reset
void handleSystemReset() {
  // Reiniciar todo el sintetizador
  allNotesOff();
  // También reiniciar otros parámetros si es necesario
  waveformType = 0;
  DETUNE = 0;
  olddetune = 0;
  LFO = 1;
}

byte ReadDipSwitch() {
  byte value = 0;
  if (digitalRead(DIP_SW4) == LOW) value += 1;
  if (digitalRead(DIP_SW3) == LOW) value += 2;
  if (digitalRead(DIP_SW2) == LOW) value += 4;
  if (digitalRead(DIP_SW1) == LOW) value += 8;
  return (value + 1);
}
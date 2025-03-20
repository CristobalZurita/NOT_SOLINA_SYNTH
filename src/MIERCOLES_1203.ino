#include <MIDI.h>
#ifndef sbi
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))
#endif
#include <wavetables.h>

// Preescalares del ADC
const unsigned char PS_2 = (1 << ADPS0);
const unsigned char PS_4 = (1 << ADPS1);
const unsigned char PS_8 = (1 << ADPS1) | (1 << ADPS0);
const unsigned char PS_16 = (1 << ADPS2);
const unsigned char PS_32 = (1 << ADPS2) | (1 << ADPS0);
const unsigned char PS_64 = (1 << ADPS2) | (1 << ADPS1);
const unsigned char PS_128 = (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);

// Constantes 0de0 tiempo en ciclos
#define DEBOUNCE_CICLOS 500  // ~10ms tiempo de debounce
#define PARPADEO_CICLOS 3000  // ~70ms para parpadeo de LED (ajustable)
#define INACTIVIDAD_CICLOS 20000      // ~400ms para inactividad
#define PULSO_MIN_CICLOS 25000       // ~1000ms mínimo para duración de pulso
#define PULSO_MAX_CICLOS 45000       // ~2000ms máximo para duración de pulso

// Frecuencias MIDI base
uint32_t NOTES[12] = {
  208065 >> 2, 220472 >> 2, 233516 >> 2, 247514 >> 2, 262149 >> 2, 277738 >> 2,
  294281 >> 2, 311779 >> 2, 330390 >> 2, 349956 >> 2, 370794 >> 2, 392746 >> 2
};

// Tablas de tasas de ataque y liberación
const uint8_t ATTrates[32] = {
  1, 2, 3, 4, 5, 8, 12, 20, 32, 37, 43, 51, 64, 85, 128, 255, 
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

const uint8_t RELrates[32] = {
  1, 9, 17, 26, 34, 42, 50, 58, 67, 75, 83, 91, 99, 108, 116, 124,
  132, 140, 148, 157, 165, 173, 181, 189, 198, 206, 214, 222, 230, 239, 247, 255
};

// Variables de formas de onda y estado
volatile uint8_t waveformType = 0;       // 0=sine, 1=triangle, 2=square, 3=saw, 4=revsaw, 5=s&h
volatile uint8_t dcoWaveformType = 0;    // 0=sine, 1=triangle, 2=square, 3=saw, 4=revsaw, 5=s&h
volatile uint8_t prevButtonState = HIGH;
volatile uint8_t prevButtonStateDCO = HIGH;

// Sistema de timing basado en ciclos
volatile uint32_t contador_ciclos = 0;

// Variables LFO y oscilador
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
uint8_t DCO = 0;
int16_t ENV;

// Variables de la secuencia LED y tempo
volatile uint8_t dcoCounter[8] = {0};
volatile uint8_t dcoSHValues[8] = {127, 127, 127, 127, 127, 127, 127, 127};
volatile uint32_t lastClockTime = 0;
volatile uint8_t clockCounter = 0;
volatile bool tempoLedState = false;
volatile uint32_t momento_encendido = 0;
volatile uint32_t duracion_pulso = PULSO_MIN_CICLOS;
volatile uint32_t lastButtonD2Time = 0;
volatile uint32_t lastButtonD3Time = 0;

// Variables MIDI
uint8_t noteVelocities[128] = {0};
volatile uint32_t lastActivityTime = 0;
volatile bool ledSequenceActive = false;
volatile uint8_t ledSequenceTotalBlinks = 0;
volatile uint8_t ledSequenceCount = 0;
volatile uint32_t ledSequenceLastTime = 0;
volatile bool notesInRelease[4] = {false, false, false, false};
volatile uint8_t releaseOscNotes[4] = {0, 0, 0, 0};
volatile bool tempoIndicationMode = false;
volatile bool attackVelocityMode = false;

// Modos de operación
#define NORMAL 0
#define BPM 1
uint8_t mode = NORMAL;

// Definición de pines DIP switch
#define DIP_SW1 5
#define DIP_SW2 6
#define DIP_SW3 7
#define DIP_SW4 8

// Configuración MIDI
MIDI_CREATE_DEFAULT_INSTANCE();
byte MIDI_CHANNEL = 1;

// Función para comprobar si ha pasado cierto tiempo
// Maneja correctamente el desbordamiento
bool tiempo_pasado(uint32_t tiempo_inicial, uint32_t intervalo) {
  uint32_t tiempo_actual = contador_ciclos;
  
  // Manejar desbordamiento
  if (tiempo_actual < tiempo_inicial) {
    return (0xFFFFFFFF - tiempo_inicial + tiempo_actual) >= intervalo;
  }
  
  return (tiempo_actual - tiempo_inicial) >= intervalo;
}

// Prototipos de funciones MIDI
void midiNoteOffHandler(byte channel, byte note, byte velocity);
void midiNoteOnHandler(byte channel, byte note, byte velocity);
void handleControlChange(byte channel, byte control, byte value);
void handleStop();
void handleStart();
void handleSystemReset();
void handleContinue();
void handleClock();
void allNotesOff();
uint32_t MIDI2FREQ(byte note);
void handleMIDINOTE(uint8_t message, uint8_t note, uint8_t vel);
byte ReadDipSwitch();

void setup() {
  // Configuración de pines
  pinMode(11, OUTPUT);
  pinMode(10, OUTPUT);
  pinMode(2, INPUT_PULLUP);  // D2 como botón con pull-up
  pinMode(12, OUTPUT);       // D12 como LED indicador
  pinMode(3, INPUT_PULLUP);
  pinMode(13, OUTPUT);
  
  // Configuración de timers e interrupciones
  cli();  // Deshabilitar interrupciones
  
  // Configurar Timer1 (audio principal)
  TCCR1B = (TCCR1B & ~_BV(WGM13)) | _BV(WGM12);
  TCCR1A = TCCR1A & ~(_BV(WGM11) | _BV(WGM10));
  TCCR1B = (TCCR1B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  OCR1A = 758;
  TIMSK1 |= _BV(OCIE1A);
  
  // Configurar Timer0 (LFO)
  TCCR0A = 0;
  TCCR0B = 0;
  TCNT0 = 0;
  OCR0A = 255;
  TCCR0A |= (1 << WGM01);
  TCCR0B |= (1 << CS02) | (0 << CS01) | (1 << CS00);
  TIMSK0 |= (1 << OCIE0A);
  
  sei();  // Habilitar interrupciones
  
  // Configurar UART para MIDI (31250 baud)
  UBRR0H = ((F_CPU / 16 + 31250 / 2) / 31250 - 1) >> 8;
  UBRR0L = ((F_CPU / 16 + 31250 / 2) / 31250 - 1);
  UCSR0C |= (1 << UCSZ01) | (1 << UCSZ00);
  UCSR0B |= _BV(RXEN0);
  UCSR0B |= _BV(RXCIE0);
  
  // Configurar Timer2 (PWM de audio)
  ASSR &= ~(_BV(EXCLK) | _BV(AS2));
  TCCR2A |= _BV(WGM21) | _BV(WGM20);
  TCCR2B &= ~_BV(WGM22);
  TCCR2A = (TCCR2A | _BV(COM2A1)) & ~_BV(COM2A0);
  TCCR2A &= ~(_BV(COM2B1) | _BV(COM2B0));
  TCCR2B = (TCCR2B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  OCR2A = 128;
  
  // Inicializar valores
  BENDoffset = analogRead(5);
  
  // Configurar ADC
  ADCSRA &= ~PS_128;
  ADCSRA |= PS_128;
  ADMUX = 69;
  sbi(ADCSRA, ADSC);
  
  // Configurar pines DIP switch
  pinMode(DIP_SW1, INPUT_PULLUP);
  pinMode(DIP_SW2, INPUT_PULLUP);
  pinMode(DIP_SW3, INPUT_PULLUP);
  pinMode(DIP_SW4, INPUT_PULLUP);
  
  // Inicializar MIDI
  MIDI_CHANNEL = ReadDipSwitch();
  MIDI.begin(MIDI_CHANNEL);
  MIDI.setThruFilterMode(midi::Thru::Off);
  MIDI.setHandleNoteOff(midiNoteOffHandler);
  MIDI.setHandleNoteOn(midiNoteOnHandler);
  MIDI.setHandleControlChange(handleControlChange);
  MIDI.setHandleStop(handleStop);
  MIDI.setHandleSystemReset(handleSystemReset);
  MIDI.setHandleClock(handleClock);
  MIDI.setHandleContinue(handleContinue);
}

void loop() {
  int8_t MUX = 2;
  
  while (1) {
    MIDI.read();
    digitalWrite(10, TRIG);
    uint8_t buttonD2 = digitalRead(2);
    uint8_t buttonD3 = digitalRead(3);
    uint32_t tiempo_actual = contador_ciclos;
    
    // LED sequence handling
    if (ledSequenceActive) {
      if (contador_ciclos - ledSequenceLastTime >= 210) { // ~10ms para parpadeo
        digitalWrite(13, !digitalRead(13));  // Alternar LED
        
        if (digitalRead(13) == LOW) {  // Contamos cuando se apaga
          ledSequenceCount++;
          if (ledSequenceCount >= ledSequenceTotalBlinks) {
            ledSequenceActive = false;
            digitalWrite(13, LOW);
          }
        }
        
        ledSequenceLastTime = contador_ciclos;
      }
    }
    
    if (mode == BPM) {
      // Botones para volver a modo normal con debounce
      if ((buttonD2 == HIGH && prevButtonStateDCO == LOW && 
           (tiempo_actual - lastButtonD2Time) > DEBOUNCE_CICLOS) || 
          (buttonD3 == HIGH && prevButtonState == LOW && 
           (tiempo_actual - lastButtonD3Time) > DEBOUNCE_CICLOS)) {
        
        mode = NORMAL;
        lastActivityTime = tiempo_actual;
        digitalWrite(12, LOW);
        digitalWrite(13, LOW);
        
        // Actualizar los tiempos del último press
        if (buttonD2 == HIGH && prevButtonStateDCO == LOW) {
          lastButtonD2Time = tiempo_actual;
        }
        if (buttonD3 == HIGH && prevButtonState == LOW) {
          lastButtonD3Time = tiempo_actual;
        }
      }
      
      // Control de LEDs según tempo
      if (tempoLedState && momento_encendido == 0) {
        digitalWrite(12, HIGH);
        digitalWrite(13, HIGH);
        momento_encendido = tiempo_actual;
      }
    } else {
      
      if (mode == NORMAL) {
        static uint32_t lastLedToggleTime = 0;
        static uint8_t ledBlinkCounter = 0;
        static uint8_t ledBlinkState = LOW;
        static uint8_t targetBlinks = 0;
        static uint8_t currentLed = 0;
        static bool isBlinking = false;
        
        // Actualizar tiempo de actividad cuando cambia el estado de un botón
        if ((buttonD2 != prevButtonStateDCO) || (buttonD3 != prevButtonState)) {
          lastActivityTime = tiempo_actual;
        }
        
        // Para botón D2 (DCO waveform) - Con debounce
        if (buttonD2 == HIGH && prevButtonStateDCO == LOW && 
            (tiempo_actual - lastButtonD2Time) > DEBOUNCE_CICLOS) {
          lastActivityTime = tiempo_actual;
          lastButtonD2Time = tiempo_actual;  // Actualizar tiempo de último press
          
          dcoWaveformType = (dcoWaveformType + 1) % 6;
          targetBlinks = dcoWaveformType + 1;  
          ledBlinkCounter = 0;
          ledBlinkState = HIGH;
          lastLedToggleTime = tiempo_actual;
          currentLed = 12;
          isBlinking = true;
          digitalWrite(currentLed, HIGH);
        }
        
        // Para botón D3 (LFO waveform) - Con debounce
        if (buttonD3 == HIGH && prevButtonState == LOW && 
            (tiempo_actual - lastButtonD3Time) > DEBOUNCE_CICLOS) {
          lastActivityTime = tiempo_actual;
          lastButtonD3Time = tiempo_actual;  // Actualizar tiempo de último press
          
          waveformType = (waveformType + 1) % 6;
          targetBlinks = waveformType + 1;
          ledBlinkCounter = 0;
          ledBlinkState = HIGH;
          lastLedToggleTime = tiempo_actual;
          currentLed = 13;
          isBlinking = true;
          digitalWrite(currentLed, HIGH);
        }
        
        if (isBlinking) {
          if (tiempo_pasado(lastLedToggleTime, PARPADEO_CICLOS)) {
            ledBlinkState = !ledBlinkState;
            digitalWrite(currentLed, ledBlinkState);
            lastLedToggleTime = tiempo_actual;
            
            if (ledBlinkState == LOW) {  // Contar solo cuando el LED se apaga
              ledBlinkCounter++;
              if (ledBlinkCounter >= targetBlinks) {
                isBlinking = false;
                digitalWrite(12, LOW);
                digitalWrite(13, LOW);
              }
            }
          }
        } 
        else {
          digitalWrite(12, LOW);
          digitalWrite(13, LOW);
        }

        // Cambiar a modo BPM después de inactividad
        if (!isBlinking && tiempo_pasado(lastActivityTime, INACTIVIDAD_CICLOS)) {
          mode = BPM;
          digitalWrite(12, LOW);
          digitalWrite(13, LOW);
        }
      }
    }
    
    // Actualizar estados previos de botones
    prevButtonStateDCO = buttonD2;
    prevButtonState = buttonD3;
    
    // Verificar apagado de LED después de pulso
    if (momento_encendido && contador_ciclos - momento_encendido >= duracion_pulso) {
      digitalWrite(12, LOW);
      digitalWrite(13, LOW);
      momento_encendido = 0;
      if (mode == BPM) {
        tempoLedState = false;
      }
    }
    
    // Procesar valores ADC según el canal MUX
    if (MUX == 2) ATTACK = ATTrates[((ADCL + (ADCH << 8)) >> 5)];      // A2 para ATTACK
    if (MUX == 3) RELEASE = RELrates[((ADCL + (ADCH << 8)) >> 5)];     // A3 para RELEASE
    if (MUX == 4) PHASERMIX = ((ADCL + (ADCH << 8)) >> 2);             // A4 para PHASERMIX
    if (MUX == 5) {
      DETUNE = ((ADCL + (ADCH << 8)) >> 3);
      MOD = ((ADCL + (ADCH << 8)) >> 2);                               // A5 para DETUNE y MOD
    }
    if (MUX == 4) LFO = (analogRead(A0) * 39) >> 8;
    OCR1A += analogRead(A1);                                          // A1 independiente
    
    // Actualizar modo GATED según RELEASE
    GATED = (RELEASE == 255) ? 1 : 0;
    
    // Actualizar frecuencias cuando cambia DETUNE
    if (DETUNE != olddetune) {
      olddetune = DETUNE;
      for (uint8_t i = 0; i < 4; i++) {
        if (FREQ[i << 1]) {
          FREQ[(i << 1) | 1] = FREQ[i << 1] + ((((FREQ[i << 1] * 5) >> 8) * DETUNE) >> 7);
        }
      }
    }
    
    // Avanzar al siguiente canal MUX
    MUX++;
    if (MUX > 5) MUX = 2;
    ADMUX = 64 | MUX;
    sbi(ADCSRA, ADSC);  // Iniciar siguiente conversión
    
    // Comprobar si ha cambiado el canal MIDI
    byte newChannel = ReadDipSwitch();
    if (newChannel != MIDI_CHANNEL) {
      allNotesOff();
      TRIG = 0;
      volume = 0;
      VCA = 0;
      
      // Reiniciar MIDI con nuevo canal
      MIDI_CHANNEL = newChannel;
      MIDI.begin(MIDI_CHANNEL);
      MIDI.setHandleNoteOff(midiNoteOffHandler);
      MIDI.setHandleNoteOn(midiNoteOnHandler);
      MIDI.setHandleControlChange(handleControlChange);
      MIDI.setHandleStop(handleStop);
      MIDI.setHandleSystemReset(handleSystemReset);
      MIDI.setHandleClock(handleClock);
      MIDI.setHandleContinue(handleContinue);
      MIDI.setThruFilterMode(midi::Thru::Off);
      
      // Iniciar secuencia de parpadeo LED para mostrar canal
      ledSequenceTotalBlinks = MIDI_CHANNEL;
      ledSequenceCount = 0;
      ledSequenceActive = true;
      ledSequenceLastTime = tiempo_actual;
      lastActivityTime = tiempo_actual;
    }
    
    // Gestionar tiempo de pulso LED para indicación de tempo
    if (momento_encendido && tiempo_pasado(momento_encendido, duracion_pulso)) {
      digitalWrite(12, LOW);
      digitalWrite(13, LOW);
      momento_encendido = 0;
      
      // Actualizar estado LED de tempo
      if (mode == BPM) {
        tempoLedState = false;
      }
    }
    
    // Procesar mensajes MIDI en el bucle principal
  
  }
}

// Interrupción Timer1 - Procesamiento de audio principal y contador de tiempo
ISR(TIMER1_COMPA_vect) {
  // Incrementar contador de ciclos
  contador_ciclos++;
  
  // Procesamiento de osciladores digitales
  DCO = 0;
  for (uint8_t i = 0; i < 8; i++) {
    if (integrators[i]) integrators[i]--;
    DCOPH[i] += FREQ[i];
    
    if (DCOPH[i] & 0x800000) {
      DCOPH[i] &= 0x7FFFFF;
      uint8_t baseValue = 28;
      
      switch(dcoWaveformType) {
        case 0: // Sine
          integrators[i] = baseValue;
          break;
        case 1: // Triangle
          if ((DCOPH[i] & 0x400000) == 0)
            integrators[i] = baseValue + 4;
          else
            integrators[i] = baseValue - 4;
          break;
        case 2: // Square
          integrators[i] = ((DCOPH[i] >> 20) & 1) ? baseValue + 10 : baseValue - 10;
          break;
        case 3: // Saw
          integrators[i] = baseValue - 8 + ((DCOPH[i] >> 19) & 0xF);
          break;
        case 4: // Reverse Saw
          integrators[i] = baseValue + 8 - ((DCOPH[i] >> 19) & 0xF);
          break;
        case 5: // Sample & Hold
          static uint8_t randVal = 123;
          if ((DCOPH[i] & 0x780000) == 0) {
            randVal = (randVal * 17 + 111) & 0xFF;
          }
          integrators[i] = baseValue - 8 + (randVal & 0xF);
          break;
      }
    }
    DCO += integrators[i];
  }
  
  // Procesamiento de línea de retardo (phaser)
  writepointer++;
  delayline[writepointer] = DCO;
  DCO += (delayline[(writepointer - lfoval2) & 255] * PHASERMIX) >> 8;
  
  // Macro de multiplicación optimizada en ASM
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
  
  // Ataque instantáneo si ATTACK = 255
  if ((ATTACK == 255) && (TRIG == 1)) VCA = 255;
  
  // Procesar envolvente
  if (!(envcnt--)) {
    envcnt = 20;
    if (VCA < volume) VCA++;
    if (VCA > volume) VCA--;
  }
  
  // Calcular salida final
  M(ENV, (int16_t)DCO, VCA);
  OCR2A = ENV;
  
  // IMPORTANTE: La línea exacta del código original para mantener el comportamiento correcto
  OCR1A = 758 - lfoval;
}

// Interrupción Timer0 - LFO y envolvente
ISR(TIMER0_COMPA_vect) {
  lfocounter += LFO;
  lfocounter2++;
  
  // Generar formas de onda LFO
  uint8_t currentWaveType = waveformType;
  switch(currentWaveType) {
    case 0: // Sine
      lfoval = (pgm_read_byte_near(sinetable + lfocounter) * MOD) >> 10;
      lfoval2 = pgm_read_byte_near(sinetable + lfocounter2++);
      break;
    case 1: // Triangle
      if (lfocounter < 128) {
        lfoval = ((lfocounter * 2) * MOD) >> 10;
      } else {
        lfoval = (((255 - lfocounter) * 2) * MOD) >> 10;
      }
      if (lfocounter2++ < 128) {
        lfoval2 = lfocounter2++ * 2;
      } else {
        lfoval2 = (255 - lfocounter2++) * 2;
      }
      break;
    case 2: // Square
      lfoval = ((lfocounter < 128) ? 0 : 255) * MOD >> 10;
      lfoval2 = (lfocounter2++ < 128) ? 0 : 255;
      break;
    case 3: // Saw
      lfoval = (lfocounter * MOD) >> 10;
      lfoval2 = lfocounter2++;
      break;
    case 4: // Reverse Saw
      lfoval = ((255 - lfocounter) * MOD) >> 10;
      lfoval2 = 255 - lfocounter2++;
      break;
    case 5: // Sample & Hold
      static uint16_t shCounter16 = 0;
      shCounter16 += LFO;
      if ((shCounter16 & 0xFF00) != ((shCounter16 - LFO) & 0xFF00)) {
        sampleHoldValue = (sampleHoldValue * 13 + (shCounter16 & 0xFF)) & 0xFF;
        lfoval2 = (lfoval2 * 17 + (shCounter16 >> 8)) & 0xFF;
      }
      lfoval = (sampleHoldValue * MOD) >> 10;
      break;
  }
  
  // Procesamiento de envolvente
  if ((TRIG == 1) && (volume < 255)) {
    volume += ATTACK;
    if (volume > 255) volume = 255;
  }
  if ((TRIG == 0) && (volume > 0)) {
    volume -= RELEASE;
    if (volume < 0) volume = 0;
  }
}

// Leer configuración DIP switch
byte ReadDipSwitch() {
  byte value = 0;
  if (digitalRead(DIP_SW4) == LOW) value += 1;
  if (digitalRead(DIP_SW3) == LOW) value += 2;
  if (digitalRead(DIP_SW2) == LOW) value += 4;
  if (digitalRead(DIP_SW1) == LOW) value += 8;
  return (value + 1);
}

// Convertir nota MIDI a frecuencia
uint32_t MIDI2FREQ(byte note) {
  uint8_t key = note % 12;
  if (note < 36) {
    uint8_t octave_shift = 0;
    if (note <= 23) octave_shift = 1;       // 12-23: down 1 octave
    if (note <= 11) octave_shift = 2;       // 0-11: down 2 octaves
    return (NOTES[key] >> (1 + octave_shift));
}
if (note > 47) {
    uint8_t octave_shift = 1;
    if (note >= 60) octave_shift = 2;       // 60-71: up 2 octaves
    if (note >= 72) octave_shift = 3;       // 72-83: up 3 octaves
    if (note >= 84) octave_shift = 4;       // 84-95: up 4 octaves
    if (note >= 96) octave_shift = 5;       // 96-107: up 5 octaves
    if (note >= 108) octave_shift = 6;      // 108-119: up 6 octaves
    if (note >= 120) octave_shift = 7;      // 120-127: up 7 octaves
    return (NOTES[key] << octave_shift);
}
  return NOTES[key];
}

void handleMIDINOTE(uint8_t message, uint8_t note, uint8_t vel) {
  uint8_t i;
  uint32_t freq;
  
  // Tratar Note On con velocidad 0 como Note Off
  if ((!vel) && (message == 0x90)) message = 0x80;
  
  // Manejo de Note Off
  if (message == 0x80) {
    for (i = 0; i < 4; i++) {
      if (OSCNOTES[i] == note) {
        // Siempre limpiar las frecuencias en Note Off
        FREQ[i << 1] = 0;
        FREQ[(i << 1) | 1] = 0;
        OSCNOTES[i] = 0;
      }
    }
    // Verificar si todas las notas están apagadas
    if (!(OSCNOTES[0] | OSCNOTES[1] | OSCNOTES[2] | OSCNOTES[3])) {
      TRIG = 0;
    }
    return;
  }
  
  // Note On
  if (message == 0x90) {
    // Si es la primera nota y GATED está activo, limpiar frecuencias
    // Esto es crítico para evitar interacciones extrañas entre notas nuevas
    if ((!TRIG) && (GATED)) {
      for (i = 0; i < 8; i++) {
        FREQ[i] = 0;
      }
    }
    
    // Verificar primero si la nota ya está sonando
    // Esto evita duplicación de notas
    bool notaExistente = false;
    for (i = 0; i < 4; i++) {
      if (OSCNOTES[i] == note) {
        // Actualizar la frecuencia y retornar
        freq = MIDI2FREQ(note);
        FREQ[i << 1] = freq;
        FREQ[(i << 1) | 1] = freq + (((freq / 50) >> 0) * DETUNE / 127);
        notaExistente = true;
        
        // Actualizamos TRIG si es necesario
        if (!TRIG) {
          TRIG = 1;
        }
        return;  // Importante: retornar aquí para evitar asignaciones múltiples
      }
    }
    
    // Si la nota no existe, buscar un slot libre
    if (!notaExistente) {
      for (i = 0; i < 4; i++) {
        if (!OSCNOTES[i]) {
          freq = MIDI2FREQ(note);
          FREQ[i << 1] = freq;
          FREQ[(i << 1) | 1] = freq + (((freq / 50) >> 0) * DETUNE / 127);
          OSCNOTES[i] = note;
          
          // Actualizamos TRIG si es necesario
          if (!TRIG) {
            TRIG = 1;
          }
          return;  // Importante: retornar inmediatamente
        }
      }
      
      // Si no hay slots libres, sobrescribir el primero como último recurso
      if (!notaExistente) {
        freq = MIDI2FREQ(note);
        FREQ[0] = freq;
        FREQ[1] = freq + (((freq / 50) >> 0) * DETUNE / 127);
        OSCNOTES[0] = note;
        
        if (!TRIG) {
          TRIG = 1;
        }
      }
    }
  }
}

// Manejadores de eventos MIDI
void midiNoteOffHandler(byte channel, byte note, byte velocity) {
  handleMIDINOTE(0x80, note, 0);
  noteVelocities[note] = 0;
}

void midiNoteOnHandler(byte channel, byte note, byte velocity) {
  noteVelocities[note] = velocity;
  if (velocity == 0) {
    midiNoteOffHandler(channel, note, 0);
    return;
  }
  byte scaledVel = map(velocity, 1, 127, 1, 255);
  handleMIDINOTE(0x90, note, scaledVel);
}

void handleControlChange(byte channel, byte control, byte value) {
  switch (control) {
    case 120:  // All Sound Off
      for (uint8_t i = 0; i < 4; i++) {
        FREQ[i << 1] = 0;
        FREQ[(i << 1) | 1] = 0;
        OSCNOTES[i] = 0;
      }
      TRIG = 0;
      volume = 0;
      VCA = 0;
      break;
    case 121:  // Reset All Controllers
      MOD = 10;
      DETUNE = 0;
      olddetune = 0;
      LFO = 1;
      break;
    case 123:  // All Notes Off
      for (uint8_t i = 0; i < 4; i++) {
        OSCNOTES[i] = 0;
      }
      TRIG = 0;
      break;
  }
}

void allNotesOff() {
  for (uint8_t i = 0; i < 4; i++) {
    FREQ[i << 1] = 0;
    FREQ[(i << 1) | 1] = 0;
    OSCNOTES[i] = 0;
  }
  TRIG = 0;
  volume = 0;
}

void handleStop() {
  lastClockTime = contador_ciclos;
  clockCounter = 0;
  if (tempoIndicationMode) {
    tempoLedState = false;
    digitalWrite(13, tempoLedState);
    digitalWrite(12, tempoLedState);
  }
  
  // Detener todos los sonidos inmediatamente
  allNotesOff();
  TRIG = 0;
}

void handleStart() {
  clockCounter = 0;  // Empezamos desde cero para contar hacia el primer beat
  lastClockTime = contador_ciclos;
  
  // Limpiar todas las notas activas
  for (uint8_t i = 0; i < 4; i++) {
    FREQ[i << 1] = 0;
    FREQ[(i << 1) | 1] = 0;
    OSCNOTES[i] = 0;
  }
  TRIG = 0;
  volume = 0;
  VCA = 0;
  
  if (mode == BPM) {
    tempoLedState = true;
    digitalWrite(12, HIGH);
    digitalWrite(13, HIGH);
  }
}

void handleSystemReset() {
  // Resetear todos los osciladores
  for (uint8_t i = 0; i < 4; i++) {
    FREQ[i << 1] = 0;
    FREQ[(i << 1) | 1] = 0;
    OSCNOTES[i] = 0;
  }
  TRIG = 0;
  volume = 0;
  VCA = 0;
  
  // Resetear parámetros
  waveformType = 0;
  DETUNE = 0;
  olddetune = 0;
  LFO = 1;
}

void handleContinue() {
  lastClockTime = contador_ciclos;
  if (mode == BPM) {
    tempoLedState = true;
    digitalWrite(12, tempoLedState);
    digitalWrite(13, tempoLedState);
  }
}

void handleClock() {
  lastClockTime = contador_ciclos;
  clockCounter++;
  
  if (clockCounter == 1 && mode == BPM) {
    digitalWrite(12, HIGH);
    digitalWrite(13, HIGH);
    momento_encendido = contador_ciclos;
    tempoLedState = true;
  }
  
  if (clockCounter >= 24) {
    clockCounter = 0;
    
    if (mode == BPM) {
      digitalWrite(12, HIGH);
      digitalWrite(13, HIGH);
      momento_encendido = contador_ciclos;
      tempoLedState = true;
      
      static uint32_t momento_beat_prev = 0;
      if (momento_beat_prev > 0) {
        duracion_pulso = (contador_ciclos - momento_beat_prev) / 8;
        if (duracion_pulso < 1000) duracion_pulso = 1000;
        if (duracion_pulso > 2000) duracion_pulso = 2000;
      }
      momento_beat_prev = contador_ciclos;
    }
  }
}
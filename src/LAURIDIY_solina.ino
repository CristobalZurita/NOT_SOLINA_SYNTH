#include <MIDI.h>
#ifndef sbi
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))
#endif
#include <wavetables.h>

// Opciones de configuración
#define DEBUG_MODE false
#define SERIAL_BAUD 115200

// Prescaler values for ADC
const unsigned char PS_2 = (1 << ADPS0);
const unsigned char PS_4 = (1 << ADPS1);
const unsigned char PS_8 = (1 << ADPS1) | (1 << ADPS0);
const unsigned char PS_16 = (1 << ADPS2);
const unsigned char PS_32 = (1 << ADPS2) | (1 << ADPS0);
const unsigned char PS_64 = (1 << ADPS2) | (1 << ADPS1);
const unsigned char PS_128 = (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);

// MIDI note frequencies (shifted right by 2)
uint32_t NOTES[12] = {
  208065 >> 2, 220472 >> 2, 233516 >> 2, 247514 >> 2, 262149 >> 2, 277738 >> 2,
  294281 >> 2, 311779 >> 2, 330390 >> 2, 349956 >> 2, 370794 >> 2, 392746 >> 2
};

// Attack and release rate tables
const uint8_t ATTrates[32] = {
  1, 2, 3, 4, 5, 8, 12, 20, 32, 37, 43, 51, 64, 85, 128, 255, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

const uint8_t RELrates[32] = {
  1, 2, 3, 4, 5, 8, 12, 20, 32, 37, 43, 51, 64, 85, 128, 255, 255, 128, 85, 64, 51, 43, 37, 32,
  20, 12, 8, 5, 4, 3, 2, 1
};

// LFO parameters
volatile uint8_t lfocounter;
volatile uint8_t lfocounter2;
volatile uint16_t lfoval;
volatile uint16_t lfoval2;
volatile uint8_t GATED = 1;
uint8_t OSCNOTES[4];
int16_t volume = 0;
uint8_t envcnt = 10;

// Waveform selection params
volatile uint8_t waveIndex = 0; // Current waveform (0-5)
const uint8_t MAX_WAVEFORM = 5;

// Botones con debounce por software
#define WAVE_DOWN_BTN 2
#define WAVE_UP_BTN 3
#define LED_PIN 13

// Manejo de botones mejorado con millis()
unsigned long lastDownButtonTime = 0;
unsigned long lastUpButtonTime = 0;
const unsigned long debounceTime = 30; // Reducido a 30ms para mejor respuesta
bool lastDownState = HIGH;
bool lastUpState = HIGH;

// LED indicator con millis()
unsigned long ledStartTime = 0;
bool ledActive = false;
const unsigned long ledDuration = 10;

// Variables para hacer no bloqueante la lectura ADC
unsigned long lastADCTime = 0;
const unsigned long ADC_INTERVAL = 1; // Intervalo mínimo entre lecturas ADC
uint8_t currentMUX = 3;
bool adcInProgress = false;

// Factores de escala para cada forma de onda
// Estos valores se ajustan para cada tipo de onda para equilibrar el volumen
const uint8_t waveScaleFactors[6] = {
  10, // Sine wave - normal
  11, // Square wave - reducido por su alto volumen
  10, // Triangle wave - normal
  10, // Saw wave - normal
  10, // Rev saw wave - normal
  11  // S&H wave - reducido para suavizar
};

//-------- Synth parameters --------------
uint32_t FREQ[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}; // DCO pitch
volatile uint32_t DETUNE = 0; // Osc spread or detune
volatile uint16_t LFO = 20; // Lfo rate 0-255
volatile uint8_t CUTOFF = 200; // freq 0-255
volatile uint8_t VCA = 255; // VCA level 0-255
volatile uint8_t ATTACK = 1; // ENV Attack rate 0-255
volatile uint8_t RELEASE = 1; // ENV Release rate 0-255
volatile uint8_t ENVELOPE = 0; // ENV Shape
volatile uint8_t TRIG = 0; // MIDItrig 1=note ON
volatile int16_t MOD; // MODwheel
volatile int16_t BENDoffset; // Pitchbend center
volatile uint32_t olddetune;

// Audio processing variables
uint32_t DCOPH[16];
uint8_t integrators[16];
uint8_t delayline[256];
volatile uint8_t writepointer;
volatile uint8_t PHASERMIX;
uint8_t DCO;
int16_t ENV;

// Variable para transición suave entre ondas
volatile uint8_t previousWaveIndex = 0;
volatile float waveTransitionFactor = 1.0;
volatile bool inWaveTransition = false;
volatile unsigned long waveTransitionStartTime = 0;
const unsigned long WAVE_TRANSITION_DURATION = 50; // 50ms de transición

/* --------- MIDI ----------- */
#define DIP_SW1 5
#define DIP_SW2 6
#define DIP_SW3 7
#define DIP_SW4 8

MIDI_CREATE_DEFAULT_INSTANCE();
byte MIDI_CHANNEL = 1;

// Control de tiempo de debug con millis()
unsigned long lastDebugTime = 0;
const unsigned long debugInterval = 500;

/*
 * Función para imprimir información de depuración (no bloqueante)
 */
void debugPrint() {
  if (!DEBUG_MODE) return;
  
  unsigned long currentTime = millis();
  if (currentTime - lastDebugTime >= debugInterval) {
    Serial.print(F("Estado: Forma="));
    Serial.print(waveIndex);
    Serial.print(F(" MOD="));
    Serial.print(MOD);
    Serial.print(F(" LFO="));
    Serial.print(LFO);
    Serial.print(F(" lfoval="));
    Serial.println(lfoval);
    lastDebugTime = currentTime;
  }
}

/*
   INITIALISE
*/
void setup() {
  // Iniciar Serial para depuración si está habilitado
  if (DEBUG_MODE) {
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("DEBUG: Sintetizador iniciado"));
  }
  
  // PWM and GATE outputs
  pinMode(11, OUTPUT); // Audio PWM output
  pinMode(10, OUTPUT); // GATE output
  
  // Waveform selection buttons
  pinMode(WAVE_DOWN_BTN, INPUT_PULLUP);
  pinMode(WAVE_UP_BTN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  
  // Indicar inicio con LED
  digitalWrite(LED_PIN, HIGH);
  ledStartTime = millis();
  ledActive = true;
  
  // Set up Timer 1 to send a sample every interrupt.
  cli();
  // Set CTC mode
  TCCR1B = (TCCR1B & ~_BV(WGM13)) | _BV(WGM12);
  TCCR1A = TCCR1A & ~(_BV(WGM11) | _BV(WGM10));
  // No prescaler
  TCCR1B = (TCCR1B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  // Set compare register (OCR1A)
  OCR1A = 758;
  // Enable interrupt when TCNT1 == OCR1A
  TIMSK1 |= _BV(OCIE1A);
  
  // Set timer0 interrupt at 61Hz
  TCCR0A = 0;
  TCCR0B = 0;
  TCNT0 = 0;
  OCR0A = 255; // = 61Hz
  // Turn on CTC mode
  TCCR0A |= (1 << WGM01);
  // Set CS01 and CS00 bits for prescaler 1024
  TCCR0B |= (1 << CS02) | (0 << CS01) | (1 << CS00);
  // Enable timer compare interrupt
  TIMSK0 |= (1 << OCIE0A);
  sei();
  
  // Set baud rate to 31,250. Requires modification if clock speed is not 16MHz.
  UBRR0H = ((F_CPU / 16 + 31250 / 2) / 31250 - 1) >> 8;
  UBRR0L = ((F_CPU / 16 + 31250 / 2) / 31250 - 1);
  // Set frame format to 8 data bits, no parity, 1 stop bit
  UCSR0C |= (1 << UCSZ01) | (1 << UCSZ00);
  // Enable rx
  UCSR0B |= _BV(RXEN0);
  // USART RX interrupt enable bit on
  UCSR0B |= _BV(RXCIE0);
  
  // Set up Timer 2 to do pulse width modulation on the speaker pin.
  ASSR &= ~(_BV(EXCLK) | _BV(AS2));
  // Set fast PWM mode
  TCCR2A |= _BV(WGM21) | _BV(WGM20);
  TCCR2B &= ~_BV(WGM22);
  // Do non-inverting PWM on pin OC2A (pin 11)
  TCCR2A = (TCCR2A | _BV(COM2A1)) & ~_BV(COM2A0);
  TCCR2A &= ~(_BV(COM2B1) | _BV(COM2B0));
  // No prescaler
  TCCR2B = (TCCR2B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  // Set initial pulse width
  OCR2A = 128;
  
  // Set up the ADC
  BENDoffset = analogRead(5);
  ADCSRA &= ~PS_128; // Remove bits set by Arduino library
  ADCSRA |= PS_128;  // Set prescaler to 128
  ADMUX = 69;
  sbi(ADCSRA, ADSC);
  
  // MIDI channel DIP switches
  pinMode(DIP_SW1, INPUT_PULLUP);
  pinMode(DIP_SW2, INPUT_PULLUP);
  pinMode(DIP_SW3, INPUT_PULLUP);
  pinMode(DIP_SW4, INPUT_PULLUP);
  
  MIDI_CHANNEL = ReadDipSwitch();
  // Initialise MIDI
  MIDI.begin(MIDI_CHANNEL);
  MIDI.setThruFilterMode(midi::Thru::Off);
  // Initialise MIDI message handlers
  MIDI.setHandleNoteOff(midiNoteOffHandler);
  MIDI.setHandleNoteOn(midiNoteOnHandler);
  
  // Inicializar variables de transición
  previousWaveIndex = waveIndex;
}

/*
 * Non-blocking LED update with millis()
 */
void updateLED() {
  unsigned long currentTime = millis();
  
  if (ledActive && (currentTime - ledStartTime >= ledDuration)) {
    digitalWrite(LED_PIN, LOW);
    ledActive = false;
  }
}

/*
 * Manejo mejorado de botones con detección de flanco, no bloqueante (millis)
 */
void handleWaveformButtons() {
  unsigned long currentTime = millis();
  
  // Leer estado actual de los botones
  bool currentDownState = digitalRead(WAVE_DOWN_BTN);
  bool currentUpState = digitalRead(WAVE_UP_BTN);
  
  // Detectar flanco de bajada para botón DOWN (presionado)
  if (lastDownState == HIGH && currentDownState == LOW) {
    // Solo procesar si ha pasado el tiempo de debounce
    if (currentTime - lastDownButtonTime >= debounceTime) {
      // Guarda el valor anterior para transición suave
      previousWaveIndex = waveIndex;
      
      // Decrementar índice con comportamiento circular
      if (waveIndex > 0) {
        waveIndex--;
      } else {
        waveIndex = MAX_WAVEFORM;
      }
      
      // Iniciar transición suave
      inWaveTransition = true;
      waveTransitionStartTime = currentTime;
      waveTransitionFactor = 0.0;
      
      // Indicar visualmente el cambio
      digitalWrite(LED_PIN, HIGH);
      ledStartTime = currentTime;
      ledActive = true;
      
      // Actualizar tiempo para debounce
      lastDownButtonTime = currentTime;
      
      if (DEBUG_MODE) {
        Serial.print(F("Botón DOWN: waveIndex = "));
        Serial.println(waveIndex);
      }
    }
  }
  
  // Detectar flanco de bajada para botón UP (presionado)
  if (lastUpState == HIGH && currentUpState == LOW) {
    // Solo procesar si ha pasado el tiempo de debounce
    if (currentTime - lastUpButtonTime >= debounceTime) {
      // Guarda el valor anterior para transición suave
      previousWaveIndex = waveIndex;
      
      // Incrementar índice con comportamiento circular
      if (waveIndex < MAX_WAVEFORM) {
        waveIndex++;
      } else {
        waveIndex = 0;
      }
      
      // Iniciar transición suave
      inWaveTransition = true;
      waveTransitionStartTime = currentTime;
      waveTransitionFactor = 0.0;
      
      // Indicar visualmente el cambio
      digitalWrite(LED_PIN, HIGH);
      ledStartTime = currentTime;
      ledActive = true;
      
      // Actualizar tiempo para debounce
      lastUpButtonTime = currentTime;
      
      if (DEBUG_MODE) {
        Serial.print(F("Botón UP: waveIndex = "));
        Serial.println(waveIndex);
      }
    }
  }
  
  // Actualizar estados previos
  lastDownState = currentDownState;
  lastUpState = currentUpState;
  
  // Actualizar factor de transición si estamos en transición
  if (inWaveTransition) {
    unsigned long elapsedTime = currentTime - waveTransitionStartTime;
    if (elapsedTime >= WAVE_TRANSITION_DURATION) {
      // Transición completa
      waveTransitionFactor = 1.0;
      inWaveTransition = false;
    } else {
      // Progreso de la transición (0.0 a 1.0)
      waveTransitionFactor = (float)elapsedTime / WAVE_TRANSITION_DURATION;
    }
  }
}

/*
 * Función no bloqueante para manejar la conversión ADC
 */
void handleADCConversion() {
  unsigned long currentTime = millis();
  
  // Iniciar nueva conversión solo si ha pasado el intervalo y no hay una en progreso
  if (!adcInProgress && (currentTime - lastADCTime >= ADC_INTERVAL)) {
    // Seleccionar MUX
    ADMUX = 64 | currentMUX;
    // Iniciar conversión
    sbi(ADCSRA, ADSC);
    adcInProgress = true;
    lastADCTime = currentTime;
  }
  
  // Verificar si la conversión ha terminado
  if (adcInProgress && !(ADCSRA & (1 << ADSC))) {
    // Leer y procesar el resultado
    uint16_t adcResult = ADCL + (ADCH << 8);
    
    // Procesar resultados basados en canal MUX
    switch (currentMUX) {
      case 3:
        ENVELOPE = adcResult >> 5;
        ATTACK = ATTrates[ENVELOPE];
        RELEASE = RELrates[ENVELOPE];
        break;
      case 4:
        PHASERMIX = adcResult >> 2;
        LFO = analogRead(A0) * 0.15;
        break;
      case 5:
        DETUNE = adcResult >> 3;
        MOD = adcResult >> 2;
        break;
    }
    
    // Ajustes adicionales para MUX 3
    if (currentMUX == 3) {
      uint16_t clockRate = 758 + analogRead(A1) * 15;  // Base value + adjustment
      if (clockRate > 2000) clockRate = 2000;  // Upper limit
      if (clockRate < 100) clockRate = 100;    // Lower limit
      OCR1A = clockRate;
    }
    
    // Procesar GATE y DETUNE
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
    
    // Incrementar MUX para siguiente lectura
    currentMUX++;
    if (currentMUX > 5) currentMUX = 3;
    
    // Marcar conversión como completada
    adcInProgress = false;
  }
}

/*
   MAIN LOOP - Completamente no bloqueante
*/
void loop() {
  // Actualizar GATE output
  digitalWrite(10, TRIG);
  
  // Manejar LED de forma no bloqueante
  updateLED();
  
  // Manejar botones de forma mejorada y no bloqueante
  handleWaveformButtons();
  
  // Manejar conversión ADC de forma no bloqueante
  handleADCConversion();
  
  // Poll MIDI (no bloqueante)
  MIDI.read();
  
  // Imprimir información de depuración si está habilitado
  debugPrint();
}

/*
   MAIN INTERRUPT - Generación de audio
*/
ISR(TIMER1_COMPA_vect) {
  //-------------------- 8 DCO block ------------------------------------------
  DCO = 0;
  for (uint8_t i = 0; i < 8; i++) {
    if (integrators[i]) integrators[i]--; // Decrement integrators
    DCOPH[i] += FREQ[i]; // Add freq to phaseacc's
    if (DCOPH[i] & 0x800000) { // Check for integrator reset
      DCOPH[i] &= 0x7FFFFF; // Trim NCO
      integrators[i] = 28; // Reset integrator
    }
    DCO += integrators[i];
  }
  
  writepointer++;
  delayline[writepointer] = DCO;
  DCO += (delayline[(writepointer - lfoval2) & 255] * PHASERMIX) >> 8;
  
  //------------------ VCA block ------------------------------------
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
}

/*
   LFO INTERRUPT - Con manejo mejorado de wavetables y transición suave
*/
ISR(TIMER0_COMPA_vect) {
  //------------------------------ LFO Block -----------------------
  lfocounter += LFO;
  lfocounter2++;
  
  // Asegurar un valor mínimo para MOD para que los efectos sean perceptibles
  int16_t effectiveMOD = MOD;
  if (effectiveMOD < 20) effectiveMOD = 20;
  
  uint16_t currentLfoval = 0;
  uint16_t currentLfoval2 = 0;
  
  // Leer valores de la forma de onda actual
  switch (waveIndex) {
    case 0: // Sine wave
      currentLfoval = (pgm_read_byte_near(sinetable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[0];
      currentLfoval2 = pgm_read_byte_near(sinetable + lfocounter2);
      break;
    case 1: // Square wave
      currentLfoval = (pgm_read_byte_near(squaretable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[1];
      currentLfoval2 = pgm_read_byte_near(squaretable + lfocounter2);
      break;
    case 2: // Triangle wave
      currentLfoval = (pgm_read_byte_near(triangletable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[2];
      currentLfoval2 = pgm_read_byte_near(triangletable + lfocounter2);
      break;
    case 3: // Saw wave
      currentLfoval = (pgm_read_byte_near(sawtable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[3];
      currentLfoval2 = pgm_read_byte_near(sawtable + lfocounter2);
      break;
    case 4: // Reverse saw wave
      currentLfoval = (pgm_read_byte_near(revsawtable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[4];
      currentLfoval2 = pgm_read_byte_near(revsawtable + lfocounter2);
      break;
    case 5: // Sample and hold wave
      currentLfoval = (pgm_read_byte_near(shtable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[5];
      currentLfoval2 = pgm_read_byte_near(shtable + lfocounter2);
      break;
    default: // Fallback a sine por seguridad
      currentLfoval = (pgm_read_byte_near(sinetable + lfocounter) * effectiveMOD) 
                      >> waveScaleFactors[0];
      currentLfoval2 = pgm_read_byte_near(sinetable + lfocounter2);
      break;
  }
  
  // Si estamos en transición, mezclar con la forma de onda anterior
  if (inWaveTransition && waveTransitionFactor < 1.0) {
    uint16_t previousLfoval = 0;
    uint16_t previousLfoval2 = 0;
    
    // Leer valores de la forma de onda anterior
    switch (previousWaveIndex) {
      case 0: // Sine wave
        previousLfoval = (pgm_read_byte_near(sinetable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[0];
        previousLfoval2 = pgm_read_byte_near(sinetable + lfocounter2);
        break;
      case 1: // Square wave
        previousLfoval = (pgm_read_byte_near(squaretable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[1];
        previousLfoval2 = pgm_read_byte_near(squaretable + lfocounter2);
        break;
      case 2: // Triangle wave
        previousLfoval = (pgm_read_byte_near(triangletable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[2];
        previousLfoval2 = pgm_read_byte_near(triangletable + lfocounter2);
        break;
      case 3: // Saw wave
        previousLfoval = (pgm_read_byte_near(sawtable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[3];
        previousLfoval2 = pgm_read_byte_near(sawtable + lfocounter2);
        break;
      case 4: // Reverse saw wave
        previousLfoval = (pgm_read_byte_near(revsawtable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[4];
        previousLfoval2 = pgm_read_byte_near(revsawtable + lfocounter2);
        break;
      case 5: // Sample and hold wave
        previousLfoval = (pgm_read_byte_near(shtable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[5];
        previousLfoval2 = pgm_read_byte_near(shtable + lfocounter2);
        break;
      default:
        previousLfoval = (pgm_read_byte_near(sinetable + lfocounter) * effectiveMOD) 
                         >> waveScaleFactors[0];
        previousLfoval2 = pgm_read_byte_near(sinetable + lfocounter2);
        break;
    }
    
    // Interpolar entre las dos formas de onda usando el factor de transición
    lfoval = previousLfoval * (1.0 - waveTransitionFactor) + 
             currentLfoval * waveTransitionFactor;
    lfoval2 = previousLfoval2 * (1.0 - waveTransitionFactor) + 
              currentLfoval2 * waveTransitionFactor;
  } else {
    // Sin transición, usar directamente los valores calculados
    lfoval = currentLfoval;
    lfoval2 = currentLfoval2;
  }
  
  //--------------------- ENV block ---------------------------------
  if ((TRIG == 1) && (volume < 255)) {
    volume += ATTACK;
    if (volume > 255) volume = 255;
  }
  if ((TRIG == 0) && (volume > 0)) {
    volume -= RELEASE;
    if (volume < 0) volume = 0;
  }
}

/****************
  MIDI HANDLERS
*****************/
void midiNoteOnHandler(byte channel, byte note, byte velocity) {
  handleMIDINOTE(0x90, note, 127);
}

void midiNoteOffHandler(byte channel, byte note, byte velocity) {
  handleMIDINOTE(0x80, note, 0);
}

/*
   MISC METHODS
*/
//---------------- Get the base frequency for the MIDI note ---------------
uint32_t MIDI2FREQ(byte note) {
  uint8_t key = note % 12;
  if (note < 36) return (NOTES[key] >> (1 + (35 - note) / 12));
  if (note > 47) return (NOTES[key] << ((note - 36) / 12));
  return NOTES[key];
}

//---------------- Handle Notes---------------------------------------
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
    if (!(OSCNOTES[0] | OSCNOTES[1] | OSCNOTES[2] | OSCNOTES[3])) {
      TRIG = 0;
      volume = 0;  // Reset volume to prevent sound when no notes are active
    }
    return;
  }
  
  if (message == 0x90) {
    if ((!TRIG) && (GATED)) {
      for (i = 0; i < 8; i++) {
        FREQ[i] = 0;
      }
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
        }
        return;
      }
      i++;
    }
  }
}

/*
 * Get MIDI channel from dipswitches
 */
byte ReadDipSwitch() {
  byte value = 0;
  if (digitalRead(DIP_SW4) == LOW) value += 1;
  if (digitalRead(DIP_SW3) == LOW) value += 2;
  if (digitalRead(DIP_SW2) == LOW) value += 4;
  if (digitalRead(DIP_SW1) == LOW) value += 8;
  return (value + 1);
}
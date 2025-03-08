

///////////////// 'SABADO_0803_v4'///////////////////////

#include <MIDI.h>
#include <math.h>  // Para la generación de seno sin tabla

#ifndef sbi
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))
#endif

// NO incluimos wavetables.h - todas las formas de onda serán generadas algorítmicamente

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

// LFO and envelope parameters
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
volatile uint8_t dcoWaveIndex = 0; // Current DCO waveform (0-5)
unsigned long lastButtonTime = 0; // For debouncing
unsigned long lastDCOButtonTime = 0; // For debouncing DCO button
const unsigned long debounceTime = 30; // Debounce time in ms

// LED indicator params
unsigned long ledStartTime = 0;
bool ledActive = false;
const unsigned long ledDuration = 100; // LED blink duration in ms

// DCO LED indicator params
unsigned long dcoLedStartTime = 0;
bool dcoLedActive = false;
const unsigned long dcoLedDuration = 100; // LED blink duration in ms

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

/* --------- MIDI ----------- */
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

// Waveform selection buttons
#define WAVE_DOWN_BTN 2
#define WAVE_UP_BTN 3
#define LED_PIN 13
#define DCO_LED_PIN 12

MIDI_CREATE_DEFAULT_INSTANCE();
byte MIDI_CHANNEL = 1;

// Función para generar seno algorítmicamente basado en el contador
uint8_t genSine(uint8_t counter) {
  // El valor del contador (0-255) se convierte a un ángulo (0-2π)
  float angle = (counter / 255.0) * 2.0 * 3.14159;
  // Generar valor sinusoidal entre -1 y 1, luego escalar a 0-255
  return (uint8_t)(127.0 + 127.0 * sin(angle));
}

// Función para generar onda cuadrada
uint8_t genSquare(uint8_t counter) {
  return (counter & 0x80) ? 255 : 0;
}

// Función para generar onda triangular
uint8_t genTriangle(uint8_t counter) {
  if (counter < 128) {
    return counter * 2;
  } else {
    return 255 - ((counter - 128) * 2);
  }
}

// Función para generar onda sierra
uint8_t genSaw(uint8_t counter) {
  return counter;
}

// Función para generar onda sierra invertida
uint8_t genRevSaw(uint8_t counter) {
  return 255 - counter;
}

// Función para generar sample & hold
uint8_t genSampleHold(uint8_t counter, uint8_t* lastValue) {
  // Cambiar el valor cada 32 pasos del contador
  if ((counter & 0x1F) == 0) {
    *lastValue = ((*lastValue) * 13 + counter) & 0xFF;
  }
  return *lastValue;
}

// Funciones duplicadas para DCO
uint8_t genSine2(uint8_t counter) {
  float angle = (counter / 255.0) * 2.0 * 3.14159;
  return (uint8_t)(127.0 + 127.0 * sin(angle));
}

uint8_t genSquare2(uint8_t counter) {
  return (counter & 0x80) ? 255 : 0;
}

uint8_t genTriangle2(uint8_t counter) {
  if (counter < 128) {
    return counter * 2;
  } else {
    return 255 - ((counter - 128) * 2);
  }
}

uint8_t genSaw2(uint8_t counter) {
  return counter;
}

uint8_t genRevSaw2(uint8_t counter) {
  return 255 - counter;
}

uint8_t genSampleHold2(uint8_t counter, uint8_t* lastValue) {
  if ((counter & 0x1F) == 0) {
    *lastValue = ((*lastValue) * 13 + counter) & 0xFF;
  }
  return *lastValue;
}

/*
   INITIALISE
*/
void setup() {
  // PWM and GATE outputs
  pinMode(11, OUTPUT);
  pinMode(10, OUTPUT);
  
  // Waveform selection buttons
  pinMode(WAVE_DOWN_BTN, INPUT_PULLUP);
  pinMode(WAVE_UP_BTN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  pinMode(DCO_LED_PIN, OUTPUT);
  
  // Set up Timer 1 to send a sample every interrupt.
  cli();
  // Set CTC mode
  // Have to set OCR1A *after*, otherwise it gets reset to 0!
  TCCR1B = (TCCR1B & ~_BV(WGM13)) | _BV(WGM12);
  TCCR1A = TCCR1A & ~(_BV(WGM11) | _BV(WGM10));
  // No prescaler
  TCCR1B = (TCCR1B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  // Set the compare register (OCR1A).
  // OCR1A is a 16-bit register, so we have to do this with interrupts disabled to be safe.
  OCR1A = 758; // F_CPU / SAMPLE_RATE;
  // Enable interrupt when TCNT1 == OCR1A
  TIMSK1 |= _BV(OCIE1A);
  
  // Set timer0 interrupt at 61Hz
  TCCR0A = 0; // Set entire TCCR0A register to 0
  TCCR0B = 0; // Same for TCCR0B
  TCNT0 = 0; // Initialize counter value to 0
  // Set compare match register for 62hz increments
  OCR0A = 255; // = 61Hz
  // Turn on CTC mode
  TCCR0A |= (1 << WGM01);
  // Set CS01 and CS00 bits for prescaler 1024
  TCCR0B |= (1 << CS02) | (0 << CS01) | (1 << CS00); // 1024 prescaler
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
  // Use internal clock (datasheet p.160)
  ASSR &= ~(_BV(EXCLK) | _BV(AS2));
  // Set fast PWM mode (p.157)
  TCCR2A |= _BV(WGM21) | _BV(WGM20);
  TCCR2B &= ~_BV(WGM22);
  // Do non-inverting PWM on pin OC2A (p.155)
  // On the Arduino this is pin 11.
  TCCR2A = (TCCR2A | _BV(COM2A1)) & ~_BV(COM2A0);
  TCCR2A &= ~(_BV(COM2B1) | _BV(COM2B0));
  // No prescaler (p.158)
  TCCR2B = (TCCR2B & ~(_BV(CS12) | _BV(CS11))) | _BV(CS10);
  // Set initial pulse width to the first sample.
  OCR2A = 128;
  
  // Set up the ADC
  BENDoffset = analogRead(5);
  ADCSRA &= ~PS_128; // Remove bits set by Arduino library
  // You can choose a prescaler from above. PS_16, PS_32, PS_64 or PS_128
  ADCSRA |= PS_128;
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
}

/*
   MAIN LOOP
*/
void loop() {
  int8_t MUX = 3;
  while (1) {
    digitalWrite(10, TRIG);
    
    // Check and update LED if needed (non-blocking)
    updateLED();
    
    // Check and update DCO LED if needed (non-blocking)
    updateDCOLED();
    
    // Handle waveform selection buttons (non-blocking)
    handleWaveformButtons();
    
    // Handle DCO waveform selection buttons (non-blocking)
    handleDCOWaveformButtons();
    
    //--------------- ADC block -------------------------------------
    while (bit_is_set(ADCSRA, ADSC)); // Wait for ADC EOC
    if (MUX == 5) DETUNE = ((ADCL + (ADCH << 8)) >> 3);
    if (MUX == 5) MOD = ((ADCL + (ADCH << 8)) >> 2);
    if (MUX == 4) PHASERMIX = ((ADCL + (ADCH << 8)) >> 2);
    if (MUX == 3) ENVELOPE = ((ADCL + (ADCH << 8)) >> 5);
    if (MUX == 3) ATTACK = ATTrates[ENVELOPE];
    if (MUX == 3) RELEASE = RELrates[ENVELOPE];
    if (MUX == 4) LFO = analogRead(A0) * 0.15;
    if (MUX == 3) {
      uint16_t clockRate = 758 + analogRead(A1) * 15;  // Base value + adjustment
      if (clockRate > 2000) clockRate = 2000;  // Upper limit
      if (clockRate < 100) clockRate = 100;    // Lower limit
      OCR1A = clockRate;
    }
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
    MUX++;
    if (MUX > 5) MUX = 3;
    ADMUX = 64 | MUX; // Select MUX
    sbi(ADCSRA, ADSC); // Start next conversion
    //--------------------------------------------------------------------
  }
}

/*
 * Non-blocking LED update
 */
void updateLED() {
  unsigned long currentTime = millis();
  
  if (ledActive && (currentTime - ledStartTime >= ledDuration)) {
    digitalWrite(LED_PIN, LOW);
    ledActive = false;
  }
}

/*
 * Non-blocking DCO LED update
 */
void updateDCOLED() {
  unsigned long currentTime = millis();
  
  if (dcoLedActive && (currentTime - dcoLedStartTime >= dcoLedDuration)) {
    digitalWrite(DCO_LED_PIN, LOW);
    dcoLedActive = false;
  }
}

/*
 * Non-blocking button handler for waveform selection
 * Usa solo D3 (WAVE_UP_BTN) para cambiar cíclicamente la forma de onda
 */
void handleWaveformButtons() {
  static bool lastUpState = HIGH;
  unsigned long currentTime = millis();
  
  bool currentUpState = digitalRead(WAVE_UP_BTN);
  
  // Detectar cuando se suelta el botón UP (cambio de LOW a HIGH)
  if (currentUpState == HIGH && lastUpState == LOW) {
    if (currentTime - lastButtonTime >= debounceTime) {
      // Incremento cíclico del índice de forma de onda
      waveIndex = (waveIndex + 1) % 6; // Cicla entre 0 y 5
      
      // Flash LED to indicate change (non-blocking)
      digitalWrite(LED_PIN, HIGH);
      ledStartTime = currentTime;
      ledActive = true;
      lastButtonTime = currentTime;
    }
  }
  
  // Actualizar el estado anterior
  lastUpState = currentUpState;
}

/*
 * Non-blocking button handler for DCO waveform selection
 * Usa solo D2 (WAVE_DOWN_BTN) para cambiar cíclicamente la forma de onda del DCO
 */
void handleDCOWaveformButtons() {
  static bool lastDownState = HIGH;
  unsigned long currentTime = millis();
  
  bool currentDownState = digitalRead(WAVE_DOWN_BTN);
  
  // Detectar cuando se suelta el botón DOWN (cambio de LOW a HIGH)
  if (currentDownState == HIGH && lastDownState == LOW) {
    if (currentTime - lastDCOButtonTime >= debounceTime) {
      // Incremento cíclico del índice de forma de onda para DCO
      dcoWaveIndex = (dcoWaveIndex + 1) % 6; // Cicla entre 0 y 5
      
      // Flash DCO LED to indicate change (non-blocking)
      digitalWrite(DCO_LED_PIN, HIGH);
      dcoLedStartTime = currentTime;
      dcoLedActive = true;
      lastDCOButtonTime = currentTime;
    }
  }
  
  // Actualizar el estado anterior
  lastDownState = currentDownState;
}

/*
   MAIN INTERRUPT
*/
ISR(TIMER1_COMPA_vect) {
  // Poll MIDI
  MIDI.read();
  
  //-------------------- 8 DCO block ------------------------------------------
  DCO = 0;
  static uint8_t dcoCounter = 0;
  dcoCounter++;
  
  static uint8_t shValue = 128; // Para sample & hold para DCO
  
  // Generate waveform for all active oscillators
  for (uint8_t i = 0; i < 8; i++) {
    if (integrators[i]) integrators[i]--; // Decrement integrators
    DCOPH[i] += FREQ[i]; // Add freq to phaseacc's
    if (DCOPH[i] & 0x800000) { // Check for integrator reset
      DCOPH[i] &= 0x7FFFFF; // Trim NCO
      
      // Seleccionar forma de onda según dcoWaveIndex
      uint8_t waveformValue = 0;
      switch (dcoWaveIndex) {
        case 0: // Sine wave
          waveformValue = genSine2(dcoCounter);
          break;
          
        case 1: // Square wave
          waveformValue = genSquare2(dcoCounter);
          break;
          
        case 2: // Triangle wave
          waveformValue = genTriangle2(dcoCounter);
          break;
          
        case 3: // Saw wave
          waveformValue = genSaw2(dcoCounter);
          break;
          
        case 4: // Reverse saw wave
          waveformValue = genRevSaw2(dcoCounter);
          break;
          
        case 5: // Sample and hold
          waveformValue = genSampleHold2(dcoCounter, &shValue);
          break;
          
        default: // Fallback to sine
          waveformValue = genSine2(dcoCounter);
          break;
      }
      
      integrators[i] = waveformValue >> 3; // Escalar a un rango apropiado para el integrator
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
  
  //-------------- Calc Sample freq ---------------------------------
  uint16_t baseOCR1A = OCR1A;  // Save the base value
  OCR1A = baseOCR1A - lfoval;  // Apply the LFO
  if (OCR1A < 100) OCR1A = 100;  // Set a lower limit
}

/*
   LFO INTERRUPT
*/
ISR(TIMER0_COMPA_vect) {
  //------------------------------ LFO Block -----------------------
  lfocounter += LFO;
  lfocounter2++;
  
  // Asegurar que MOD tenga un valor mínimo para escuchar el efecto
  int16_t effectiveMOD = MOD;
  if (effectiveMOD < 20) effectiveMOD = 20;  // Valor mínimo para asegurar efecto audible
  
  static uint8_t shValue1 = 128; // Para sample & hold
  static uint8_t shValue2 = 128;
  
  // Select the waveform based on waveIndex - usando funciones algoritmas
  switch (waveIndex) {
    case 0: // Sine wave (generated algorithmically)
      lfoval = (genSine(lfocounter) * effectiveMOD) >> 10;
      lfoval2 = genSine(lfocounter2);
      break;
      
    case 1: // Square wave
      lfoval = (genSquare(lfocounter) * effectiveMOD) >> 10;
      lfoval2 = genSquare(lfocounter2);
      break;
      
    case 2: // Triangle wave
      lfoval = (genTriangle(lfocounter) * effectiveMOD) >> 10;
      lfoval2 = genTriangle(lfocounter2);
      break;
      
    case 3: // Saw wave
      lfoval = (genSaw(lfocounter) * effectiveMOD) >> 10;
      lfoval2 = genSaw(lfocounter2);
      break;
      
    case 4: // Reverse saw wave
      lfoval = (genRevSaw(lfocounter) * effectiveMOD) >> 10;
      lfoval2 = genRevSaw(lfocounter2);
      break;
      
    case 5: // Sample and hold
      lfoval = (genSampleHold(lfocounter, &shValue1) * effectiveMOD) >> 10;
      lfoval2 = genSampleHold(lfocounter2, &shValue2);
      break;
      
    default: // Fallback to sine
      lfoval = (genSine(lfocounter) * effectiveMOD) >> 10;
      lfoval2 = genSine(lfocounter2);
      break;
  }
  
  // Make the effect more noticeable
  lfoval = lfoval * 2;  // Double the effect for better audibility
  if (lfoval > 255) lfoval = 255;  // Ensure it doesn't exceed the maximum
  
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
// codigo bueno
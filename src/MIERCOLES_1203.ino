/*
  Basado en Arduino String Synth de Jan Ostman, la adaptación MIDI de
  Dave Field / Take The Moon y el control de pitch/LFO de LAURI'S DIY CHANNEL.
  Modificaciones originales: CC BY-NC-SA 4.0.
*/

#include <MIDI.h>
#include <util/atomic.h>
#ifndef sbi
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))
#endif
#include <wavetables.h>
#include <dco_bandlimited.h>
#include <arp_state.h>
#include <envelope_state.h>
#include <note_state.h>
#include <synth_math.h>

const uint8_t PS_128 = _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);

// Timer0 actualiza el LFO a 976,5625 Hz y divide por 16 para el control a 61,035 Hz.
#define TIMER0_TOP 255UL
#define TIMER0_PRESCALER 64UL
#define TIMER0_TICKS_POR_CONTROL 16UL
#define TICK_CONTROL_US \
  ((uint32_t)((TIMER0_PRESCALER * (TIMER0_TOP + 1ULL) * \
               TIMER0_TICKS_POR_CONTROL * 1000000ULL) / F_CPU))
#define MS_A_TICKS(ms) ((((uint32_t)(ms) * 1000UL) + TICK_CONTROL_US - 1UL) / TICK_CONTROL_US)
#define DEBOUNCE_TICKS MS_A_TICKS(24UL)
#define PARPADEO_TICKS MS_A_TICKS(142UL)
#define INACTIVIDAD_TICKS MS_A_TICKS(950UL)
#define PARPADEO_CANAL_TICKS MS_A_TICKS(10UL)
#define PULSO_MIN_TICKS MS_A_TICKS(47UL)
#define PULSO_MAX_TICKS MS_A_TICKS(95UL)

#define AUDIO_OCR_MIN_ORIGINAL_FM 927U
#define AUDIO_OCR_MIN_TABLAS_SH 1023U
// Peores rutas con flanger, ring y bitcrusher; verificar con tools/verify_isr_timing.py.
#define ISR_CICLOS_MEDIDOS_ORIGINAL 776U
#define ISR_CICLOS_MEDIDOS_FM 720U
#define ISR_CICLOS_MEDIDOS_TABLAS 829U
#define ISR_CICLOS_MEDIDOS_SH 831U
#define ISR_CICLOS_UART_RX 77U
#define ISR_MARGEN_MINIMO 128U
#define NOTA_LIBRE 0xFFU
#define FREQ_A_FASE_SHIFT 7U
#define FREQ_REDONDEO (1UL << (FREQ_A_FASE_SHIFT - 1U))
#define LFO_A_FASE_SHIFT 4U
#define LFO_INCREMENTO_INICIAL (1U << LFO_A_FASE_SHIFT)

#define ONDA_SENO 0U
#define ONDA_TRIANGULO 1U
#define ONDA_CUADRADA 2U
#define ONDA_SIERRA 3U
#define ONDA_SIERRA_INVERSA 4U
#define ONDA_SAMPLE_HOLD 5U
#define CANTIDAD_ONDAS_LFO 6U

#define DCO_ORIGINAL 0U
#define DCO_PRIMERA_TABLA 1U
#define DCO_SENO DCO_PRIMERA_TABLA
#define DCO_TRIANGULO 2U
#define DCO_CUADRADA 3U
#define DCO_SIERRA 4U
#define DCO_SIERRA_INVERSA 5U
#define DCO_SAMPLE_HOLD 6U
#define DCO_FM 7U
#define CANTIDAD_ONDAS_DCO 8U

#define CANTIDAD_VOCES 4U
#define CANTIDAD_VOCES_FM 2U
#define CANTIDAD_OSCILADORES 8U
#define MIDI_CLOCKS_POR_NEGRA 24U
#define DIVISOR_PULSO_LED 8U

#define PIN_BOTON_DCO 2U
#define PIN_BOTON_LFO 3U
#define PIN_595_DATOS 4U
#define PIN_595_RELOJ 9U
#define PIN_GATE 10U
#define PIN_AUDIO_PWM 11U
#define PIN_595_LATCH 12U

#define MASCARA_MUX 0x07U
#define BIT_LED_DCO 3U
#define BIT_LED_LFO 4U
#define BIT_LED_EFECTO 5U
#define BIT_LED_ARP 6U

#define ADC_LFO 0U
#define ADC_PERIODO 1U
#define ADC_ATTACK 2U
#define ADC_RELEASE 3U
#define ADC_CONTROLES_MUX 4U
#define ADC_DETUNE 5U

#define MUX_FLANGER 0U
#define MUX_PROFUNDIDAD_LFO 1U
#define MUX_DECAY 2U
#define MUX_SUSTAIN 3U
#define MUX_FUZZ 4U
#define MUX_RING_MIX 5U
#define MUX_FM_INDEX 6U
#define MUX_ARP_RATE 7U

#define FUZZ_HARD 0U
#define FUZZ_FOLD 1U
#define FUZZ_BITCRUSH 2U
#define CANTIDAD_TIPOS_FUZZ 3U

#define FM_ALGORITMO_FM 0U
#define FM_ALGORITMO_ADITIVO 1U
#define FM_ALGORITMO_RING 2U
#define CANTIDAD_ALGORITMOS_FM 3U

#define ARP_OFF 0U
#define ARP_UP 1U
#define ARP_DOWN 2U
#define ARP_UP_DOWN 3U
#define ARP_RANDOM 4U
#define CANTIDAD_MODOS_ARP 5U
#define ARP_MAX_NOTAS 16U
#define ARP_NOTA_LIBRE 0xFFU
#define ARP_TIMEOUT_CLOCK_TICKS MS_A_TICKS(500UL)
// Usar piso: el apagado debe ocurrir antes, no después, de los 300 ms MIDI.
#define ACTIVE_SENSING_TIMEOUT_TICKS (300000UL / TICK_CONTROL_US)

#define CC_MOD_WHEEL 1U
#define CC_DCO_FORMA 14U
#define CC_LFO_FORMA 15U
#define CC_FM_RATIO 16U
#define CC_FM_FEEDBACK 17U
#define CC_FM_ALGORITMO 18U
#define CC_FUZZ_TIPO 19U
#define CC_FUZZ_DRIVE 20U
#define CC_FUZZ_MIX 21U
#define CC_RING_NOTA 22U
#define CC_RING_MIX 23U
#define CC_DECAY 24U
#define CC_SUSTAIN 25U
#define CC_ARP_MODO 26U
#define CC_ARP_DIVISION 27U
#define CC_ARP_GATE 28U
#define CC_ARP_OCTAVAS 29U
#define CC_ADSR_RETRIGGER 30U
#define CC_FM_INDEX 31U
#define CC_SUSTAIN_PEDAL 64U

#define CONTROL_REMOTO_LFO _BV(0)
#define CONTROL_REMOTO_DECAY _BV(1)
#define CONTROL_REMOTO_SUSTAIN _BV(2)
#define CONTROL_REMOTO_FUZZ _BV(3)
#define CONTROL_REMOTO_RING _BV(4)
#define CONTROL_REMOTO_FM_INDEX _BV(5)

static_assert(CANTIDAD_OSCILADORES == (CANTIDAD_VOCES * 2U),
              "Cada voz requiere dos osciladores");
static_assert(ARP_MAX_NOTAS <= 16U,
              "Las cuentas del arpegiador asumen un máximo de 16 notas");
static_assert(ACTIVE_SENSING_TIMEOUT_TICKS > 0U &&
                  ACTIVE_SENSING_TIMEOUT_TICKS * TICK_CONTROL_US <= 300000UL,
              "Active Sensing debe silenciar antes de 300 ms");
static_assert((AUDIO_OCR_MIN_ORIGINAL_FM + 1U) >=
                  (ISR_CICLOS_MEDIDOS_ORIGINAL + ISR_MARGEN_MINIMO),
              "Timer1 sin margen para DCO original");
static_assert((AUDIO_OCR_MIN_ORIGINAL_FM + 1U) >=
                  (ISR_CICLOS_MEDIDOS_FM + ISR_MARGEN_MINIMO),
              "Timer1 sin margen para FM");
static_assert((AUDIO_OCR_MIN_TABLAS_SH + 1U) >=
                  (ISR_CICLOS_MEDIDOS_TABLAS + ISR_MARGEN_MINIMO),
              "Timer1 sin margen para DCO de tabla");
static_assert((AUDIO_OCR_MIN_TABLAS_SH + 1U) >=
                  (ISR_CICLOS_MEDIDOS_SH + ISR_MARGEN_MINIMO),
              "Timer1 sin margen para Sample & Hold");
static_assert(ISR_MARGEN_MINIMO >= (ISR_CICLOS_UART_RX + 32U),
              "El margen debe absorber UART RX y jitter adicional");

// Frecuencias MIDI base
const uint32_t NOTES[12] PROGMEM = {
  208065 >> 2, 220472 >> 2, 233516 >> 2, 247514 >> 2, 262149 >> 2, 277738 >> 2,
  294281 >> 2, 311779 >> 2, 330390 >> 2, 349956 >> 2, 370794 >> 2, 392746 >> 2
};

// Tablas de tasas de ataque y liberación
const uint8_t ATTrates[32] PROGMEM = {
  1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 56,
  64, 72, 80, 88, 96, 104, 112, 120, 128, 144, 160, 176,
  192, 216, 240, 255
};

const uint8_t RELrates[32] PROGMEM = {
  1, 9, 17, 26, 34, 42, 50, 58, 67, 75, 83, 91, 99, 108, 116, 124,
  132, 140, 148, 157, 165, 173, 181, 189, 198, 206, 214, 222, 230, 239, 247, 255
};

// Relaciones musicales del operador FM en formato Q8.8.
const uint16_t FMRatiosQ8[16] PROGMEM = {
  64U, 128U, 256U, 384U, 512U, 640U, 768U, 1024U,
  1280U, 1536U, 1792U, 2048U, 2304U, 3072U, 3840U, 4096U
};

// Pulsos MIDI Clock por paso: 1/2, 1/4, 1/8, 1/16, 1/32 y tresillo de 1/16.
const uint8_t ARPClocksPorPaso[6] PROGMEM = {
  48U, 24U, 12U, 6U, 3U, 4U
};

// LFO: seno, triángulo, cuadrada, sierra, sierra inversa y S&H.
volatile uint8_t waveformType = ONDA_SENO;
// DCO: original Solina, cinco tablas, S&H y FM de dos operadores.
volatile uint8_t dcoWaveformType = DCO_ORIGINAL;
uint8_t prevButtonState = HIGH;
uint8_t prevButtonStateDCO = HIGH;

// Sistema de timing basado en ciclos
volatile uint32_t contador_ciclos = 0;

// Variables LFO y oscilador
uint8_t sampleHoldValue = 127;
uint16_t lfocounter;
uint8_t lfocounter2;
volatile int8_t lfoPitchOffset;
volatile uint8_t lfoval2;
uint8_t GATED = 1;
uint8_t OSCNOTES[CANTIDAD_VOCES];
uint8_t OSCNOTECOUNTS[CANTIDAD_VOCES];
bool OSCNOTESUSTAINED[CANTIDAD_VOCES];
uint8_t siguienteVozRobada = 0;
volatile uint8_t volume = 0;
// El bucle de audio relee FREQ en cada ISR y las escrituras del loop son atómicas.
// No usar volatile aquí: AVR-GCC pierde el recorrido por punteros y excede el período mínimo.
uint16_t FREQ[CANTIDAD_OSCILADORES] = {0};
// Cada oscilador apunta al banco que corresponde a su incremento de fase.
// Las escrituras del loop se hacen atómicamente junto con FREQ.
const uint8_t* dcoTables[CANTIDAD_OSCILADORES] = {nullptr};
uint8_t DETUNE = 0;
volatile uint16_t LFO = LFO_INCREMENTO_INICIAL;
volatile uint8_t ATTACK = 1;
volatile uint8_t DECAY = 32;
volatile uint8_t SUSTAIN = 192;
volatile uint8_t RELEASE = 1;
volatile uint8_t TRIG = 0;
volatile uint8_t MOD;
volatile uint16_t samplePeriod = AUDIO_OCR_MIN_ORIGINAL_FM;
uint8_t olddetune;
uint16_t DCOPH[CANTIDAD_OSCILADORES];
uint8_t integrators[CANTIDAD_OSCILADORES];
uint8_t dcoDcOffsets[CANTIDAD_OSCILADORES];
int8_t delayline[256];
uint8_t writepointer;
volatile uint8_t FLANGER_MIX;
volatile uint8_t estadoEnvolvente = ENV_IDLE;
volatile uint8_t solicitudRetrigger = 0;
volatile uint8_t envelopePeak = 255;
uint16_t envelopeLevelQ8 = 0;
uint8_t modoRetriggerAdsr = 0;
uint16_t pitchBendFactorQ15 = 32768U;
bool sustainPedalActivo = false;

volatile uint8_t FM_INDEX = 0;
uint16_t fmRatioQ8 = 256U;
volatile uint8_t fmFeedback = 0;
volatile uint8_t fmAlgorithm = FM_ALGORITMO_FM;
int8_t fmFeedbackState[CANTIDAD_VOCES_FM] = {0};

volatile uint8_t FUZZ_DRIVE = 0;
volatile uint8_t FUZZ_MIX = 255;
volatile uint8_t fuzzType = FUZZ_HARD;
volatile uint8_t RING_MIX = 0;
volatile uint16_t ringIncrement = 0;
uint16_t ringPhase = 0;
uint8_t ringMidiNote = 57;

uint8_t estado595 = 0;
uint8_t canalMuxControles = 0;
uint8_t controlesRemotos = 0;
uint16_t adcFiltroDirecto[6] = {0};
uint16_t adcFiltroMux[8] = {0};
uint8_t adcDirectoInicializado = 0;
uint8_t adcMuxInicializado = 0;

uint8_t arpMode = ARP_OFF;
uint8_t arpDivision = 3;
uint8_t arpGate = 96;
uint8_t arpOctaves = 1;
uint8_t arpRate = 102;
uint8_t arpHeldNotes[ARP_MAX_NOTAS];
uint8_t arpHeldVelocities[ARP_MAX_NOTAS];
uint8_t arpHeldCounts[ARP_MAX_NOTAS];
bool arpHeldReleased[ARP_MAX_NOTAS];
uint8_t arpHeldCount = 0;
uint8_t arpPosition = 0;
int8_t arpDirection = 1;
uint8_t arpCurrentNote = ARP_NOTA_LIBRE;
uint8_t arpRandomState = 0x5D;
uint16_t arpInternalStepCounter = 0;
uint16_t arpInternalGateCounter = 0;
uint16_t arpInternalStepTicks = 122;
uint16_t arpInternalGateTicks = 92;
uint8_t arpExternalStepCounter = 0;
uint8_t arpExternalGateCounter = 0;
bool arpExternalClock = false;
bool arpTransportStopped = false;
uint32_t arpLastMidiClockTime = 0;
volatile uint8_t arpPendingInternalTicks = 0;
bool activeSensingArmado = false;
uint32_t activeSensingUltimaActividad = 0;

// Variables de la secuencia LED y tempo
uint8_t dcoSHValues[CANTIDAD_OSCILADORES] = {
  127, 127, 127, 127, 127, 127, 127, 127
};
uint8_t clockCounter = 0;
bool tempoLedState = false;
uint32_t momento_encendido = 0;
uint32_t momento_beat_prev = 0;
uint32_t duracion_pulso = PULSO_MIN_TICKS;
uint32_t lastButtonD2Time = 0U - DEBOUNCE_TICKS;
uint32_t lastButtonD3Time = 0U - DEBOUNCE_TICKS;

uint32_t lastActivityTime = 0;
bool ledSequenceActive = false;
uint8_t ledSequenceTotalBlinks = 0;
uint8_t ledSequenceCount = 0;
uint32_t ledSequenceLastTime = 0;
struct EstadoParpadeoForma {
  uint32_t ultimoCambio;
  uint8_t objetivo;
  uint8_t contador;
  uint8_t estado;
  bool activo;
};
EstadoParpadeoForma parpadeoDco = {0, 0, 0, LOW, false};
EstadoParpadeoForma parpadeoLfo = {0, 0, 0, LOW, false};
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
// SysExMaxSize oculta intencionalmente el valor estático de DefaultSettings.
struct ConfiguracionMIDI : public midi::DefaultSettings {
  // No hay manejador SysEx; tres bytes mantienen válido el parser y ahorran SRAM.
  // cppcheck-suppress duplInheritedMember
  static const unsigned SysExMaxSize = 3;
};
midi::SerialMIDI<HardwareSerial> transporteMIDI(Serial);
midi::MidiInterface<decltype(transporteMIDI), ConfiguracionMIDI> MIDI(transporteMIDI);
byte MIDI_CHANNEL = 1;

uint32_t leerContadorCiclos() {
  uint32_t tiempo_actual;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    tiempo_actual = contador_ciclos;
  }
  return tiempo_actual;
}

// La resta sin signo maneja correctamente el desbordamiento.
bool tiempo_pasado(uint32_t tiempo_inicial, uint32_t intervalo) {
  return intervaloCumplido(
      leerContadorCiclos(), tiempo_inicial, intervalo);
}

// Prototipos de funciones MIDI
void midiNoteOffHandler(byte channel, byte note, byte velocity);
void midiNoteOnHandler(byte channel, byte note, byte velocity);
void handleControlChange(byte channel, byte control, byte value);
void handlePitchBend(byte channel, int bend);
void handleActiveSensing();
void handleStop();
void handleStart();
void handleSystemReset();
void handleContinue();
void handleClock();
void allNotesOff();
void configurarMIDI();
bool detectarPulsacion(uint8_t estado, uint8_t estadoAnterior,
                       uint32_t tiempo, uint32_t& ultimaPulsacion);
void actualizar595();
void escribirSalida595(uint8_t bit, uint8_t estado);
uint8_t leerSalida595(uint8_t bit);
void seleccionarCanalMux(uint8_t canal);
void iniciarParpadeoForma(uint8_t bitLed, uint8_t cantidad, uint32_t tiempo);
void actualizarParpadeoForma(EstadoParpadeoForma& parpadeo, uint8_t bitLed,
                             uint32_t tiempo);
bool hayParpadeoForma();
void cancelarParpadeosForma();
void reiniciarTemporizacionTempo();
void actualizarIndicadoresExpansion();
uint16_t filtrarAdc(uint16_t valor, uint16_t& estado,
                    uint8_t mascara, uint8_t& inicializados);
static inline __attribute__((always_inline))
const uint8_t* seleccionarTabla(uint8_t tipoOnda);
void escribirFrecuenciasVoz(uint8_t voz, uint32_t frecuencia);
void apagarFrecuenciasVoz(uint8_t voz);
void apagarTodasLasFrecuencias();
uint16_t calcularIncrementoDco(uint32_t frecuencia);
uint8_t seleccionarBancoDco(uint16_t incremento);
const uint8_t* seleccionarTablaDco(uint8_t tipoDco, uint16_t incremento);
void cambiarFormaDco(uint8_t nuevaForma);
bool hayNotasActivas();
void solicitarRetriggerEnvolvente(bool primeraNota);
void actualizarEnvolvente();
static inline __attribute__((always_inline)) int16_t generarDcoOriginal();
template <bool sampleHold>
static inline __attribute__((always_inline)) int16_t generarDcoAlternativo();
static inline __attribute__((always_inline)) int16_t generarDcoFm();
static inline __attribute__((always_inline))
int16_t multiplicarQ8(int16_t valor, uint8_t ganancia);
static inline __attribute__((always_inline)) int16_t aplicarRingMod(int16_t audio);
static inline __attribute__((always_inline)) int16_t aplicarFuzz(int16_t audio);
void actualizarRatioFm(uint8_t valor);
void actualizarFrecuenciasActivas();
void actualizarIncrementoRing();
void restablecerControladores(bool reinicioSistema);
void liberarSustain();
void actualizarTemporizacionArp();
void limpiarNotasArp();
void agregarNotaArp(uint8_t note, uint8_t velocity);
void quitarNotaArp(uint8_t note);
void avanzarArpegiador();
void silenciarNotaArp();
void reiniciarSecuenciaArp(bool reproducir);
void procesarTickArp(bool relojExterno);
void procesarTicksArpInternos();
void procesarNotaSintetizador(midi::MidiType message, uint8_t note, uint8_t vel,
                              bool respetarSustain);
uint32_t MIDI2FREQ(byte note);
// Evitar que LTO duplique el manejador completo en Note On y Note Off.
void handleMIDINOTE(midi::MidiType message, uint8_t note, uint8_t vel)
    __attribute__((noinline));
byte ReadDipSwitch();

void configurarMIDI() {
  MIDI.begin(MIDI_CHANNEL);
  MIDI.setThruFilterMode(midi::Thru::Off);
  MIDI.setHandleNoteOff(midiNoteOffHandler);
  MIDI.setHandleNoteOn(midiNoteOnHandler);
  MIDI.setHandleControlChange(handleControlChange);
  MIDI.setHandlePitchBend(handlePitchBend);
  MIDI.setHandleActiveSensing(handleActiveSensing);
  MIDI.setHandleStop(handleStop);
  MIDI.setHandleStart(handleStart);
  MIDI.setHandleSystemReset(handleSystemReset);
  MIDI.setHandleClock(handleClock);
  MIDI.setHandleContinue(handleContinue);
}

static inline __attribute__((always_inline))
const uint8_t* seleccionarTabla(uint8_t tipoOnda) {
  if (tipoOnda == ONDA_SENO) return sinetable;
  if (tipoOnda == ONDA_TRIANGULO) return triangletable;
  if (tipoOnda == ONDA_CUADRADA) return squaretable;
  if (tipoOnda == ONDA_SIERRA) return sawtable;
  if (tipoOnda == ONDA_SIERRA_INVERSA) return revsawtable;
  return sinetable;
}

void actualizar595() {
  digitalWrite(PIN_595_LATCH, LOW);
  shiftOut(PIN_595_DATOS, PIN_595_RELOJ, MSBFIRST, estado595);
  digitalWrite(PIN_595_LATCH, HIGH);
}

void escribirSalida595(uint8_t bit, uint8_t estado) {
  uint8_t mascara = _BV(bit);
  uint8_t nuevoEstado =
      estado ? (estado595 | mascara) : (estado595 & (uint8_t)~mascara);
  if (nuevoEstado == estado595) {
    return;
  }
  estado595 = nuevoEstado;
  actualizar595();
}

uint8_t leerSalida595(uint8_t bit) {
  return (estado595 & _BV(bit)) ? HIGH : LOW;
}

void seleccionarCanalMux(uint8_t canal) {
  uint8_t nuevoEstado =
      (estado595 & (uint8_t)~MASCARA_MUX) | (canal & MASCARA_MUX);
  if (nuevoEstado == estado595) {
    return;
  }
  estado595 = nuevoEstado;
  actualizar595();
}

bool detectarPulsacion(uint8_t estado, uint8_t estadoAnterior,
                       uint32_t tiempo, uint32_t& ultimaPulsacion) {
  if ((estado != LOW) || (estadoAnterior != HIGH) ||
      ((tiempo - ultimaPulsacion) < DEBOUNCE_TICKS)) {
    return false;
  }
  ultimaPulsacion = tiempo;
  return true;
}

void iniciarParpadeoForma(uint8_t bitLed, uint8_t cantidad, uint32_t tiempo) {
  EstadoParpadeoForma& parpadeo =
      (bitLed == BIT_LED_DCO) ? parpadeoDco : parpadeoLfo;
  parpadeo.objetivo = cantidad;
  parpadeo.contador = 0;
  parpadeo.estado = HIGH;
  parpadeo.ultimoCambio = tiempo;
  parpadeo.activo = true;
  escribirSalida595(bitLed, HIGH);
}

void actualizarParpadeoForma(EstadoParpadeoForma& parpadeo, uint8_t bitLed,
                             uint32_t tiempo) {
  if (!parpadeo.activo ||
      ((tiempo - parpadeo.ultimoCambio) < PARPADEO_TICKS)) {
    return;
  }

  parpadeo.estado = !parpadeo.estado;
  escribirSalida595(bitLed, parpadeo.estado);
  parpadeo.ultimoCambio = tiempo;
  if (parpadeo.estado == LOW) {
    parpadeo.contador++;
    if (parpadeo.contador >= parpadeo.objetivo) {
      parpadeo.activo = false;
    }
  }
}

bool hayParpadeoForma() {
  return parpadeoDco.activo || parpadeoLfo.activo;
}

void cancelarParpadeosForma() {
  parpadeoDco.activo = false;
  parpadeoLfo.activo = false;
  escribirSalida595(BIT_LED_DCO, LOW);
  escribirSalida595(BIT_LED_LFO, LOW);
}

void reiniciarTemporizacionTempo() {
  momento_encendido = 0;
  momento_beat_prev = 0;
  duracion_pulso = PULSO_MIN_TICKS;
}

void actualizarIndicadoresExpansion() {
  bool efectoActivo =
      (FUZZ_DRIVE != 0U) || (RING_MIX != 0U) || (dcoWaveformType == DCO_FM);
  escribirSalida595(BIT_LED_EFECTO, efectoActivo ? HIGH : LOW);
  escribirSalida595(BIT_LED_ARP, (arpMode != ARP_OFF) ? HIGH : LOW);
}

uint16_t filtrarAdc(uint16_t valor, uint16_t& estado,
                    uint8_t mascara, uint8_t& inicializados) {
  if (!(inicializados & mascara)) {
    estado = valor;
    inicializados |= mascara;
    return valor;
  }
  int16_t diferencia = (int16_t)valor - (int16_t)estado;
  estado += diferencia / 4;
  return estado;
}

template <bool sampleHold>
static inline __attribute__((always_inline)) int16_t generarDcoAlternativo() {
  // La especialización elimina del ISR la decisión de forma en cada oscilador.
  int16_t dco = 0;
  for (uint8_t i = 0; i < CANTIDAD_OSCILADORES; i++) {
    uint16_t incremento = FREQ[i];
    if (!incremento) {
      continue;
    }

    uint16_t faseAnterior = DCOPH[i];
    uint16_t fase = faseAnterior + incremento;
    DCOPH[i] = fase;

    uint8_t valorOnda;
    if (sampleHold) {
      bool cicloCompleto = fase < faseAnterior;
      if (cicloCompleto) {
        dcoSHValues[i] = (dcoSHValues[i] * 17U + 111U) & 0xFFU;
      }
      valorOnda = dcoSHValues[i];
    } else {
      const uint8_t* tabla = dcoTables[i];
      valorOnda = pgm_read_byte_near(tabla + (fase >> 8));
    }
    dco += (int16_t)valorOnda - 128;
  }
  return dco >> 3;
}

static inline __attribute__((always_inline)) int16_t generarDcoOriginal() {
  uint8_t dco = 0;
  uint8_t offsetDc = 0;
  for (uint8_t i = 0; i < CANTIDAD_OSCILADORES; i++) {
    if (integrators[i]) integrators[i]--;
    uint16_t faseAnterior = DCOPH[i];
    uint16_t fase = faseAnterior + FREQ[i];
    if (fase < faseAnterior) {
      integrators[i] = 28;
    }
    DCOPH[i] = fase;
    dco += integrators[i];
    offsetDc += dcoDcOffsets[i];
  }
  return (int16_t)dco - offsetDc;
}

static inline __attribute__((always_inline)) int16_t generarDcoFm() {
  int16_t dco = 0;
  uint8_t indiceFm = FM_INDEX;
  uint8_t feedback = fmFeedback;
  uint8_t algoritmo = fmAlgorithm;

  for (uint8_t voz = 0; voz < CANTIDAD_VOCES_FM; voz++) {
    uint8_t indice = voz << 1;
    uint16_t incrementoCarrier = FREQ[indice];
    if (!incrementoCarrier) {
      continue;
    }

    uint16_t faseCarrier = DCOPH[indice] + incrementoCarrier;
    uint16_t faseMod = DCOPH[indice | 1U] + FREQ[indice | 1U];
    DCOPH[indice] = faseCarrier;
    DCOPH[indice | 1U] = faseMod;

    int16_t feedbackFase = (int16_t)fmFeedbackState[voz] * feedback;
    uint8_t muestraModIndice = (faseMod + feedbackFase) >> 8;
    int8_t muestraMod =
        (int16_t)pgm_read_byte_near(sinetable + muestraModIndice) - 128;
    fmFeedbackState[voz] = muestraMod;

    int16_t desviacionFase = (int16_t)muestraMod * indiceFm;
    uint16_t faseLecturaCarrier = faseCarrier;
    if (algoritmo == FM_ALGORITMO_FM) {
      faseLecturaCarrier += desviacionFase;
    }
    uint8_t muestraCarrierIndice = faseLecturaCarrier >> 8;
    int16_t muestraCarrier =
        (int16_t)pgm_read_byte_near(sinetable + muestraCarrierIndice) - 128;
    int16_t muestraVoz;
    if (algoritmo == FM_ALGORITMO_ADITIVO) {
      // El índice mezcla progresivamente el segundo operador.
      muestraVoz =
          muestraCarrier + multiplicarQ8(muestraMod, indiceFm);
    } else if (algoritmo == FM_ALGORITMO_RING) {
      int16_t producto = (muestraCarrier * muestraMod) >> 7;
      // Índice 0 conserva el carrier; 255 entrega prácticamente todo el ring.
      muestraVoz =
          muestraCarrier + multiplicarQ8(producto - muestraCarrier, indiceFm);
    } else {
      muestraVoz = muestraCarrier;
    }
    dco += muestraVoz;
  }
  return dco >> 2;
}

static inline __attribute__((always_inline))
int16_t multiplicarQ8(int16_t valor, uint8_t ganancia) {
  int16_t resultado;
  asm volatile (
    "clr r26 \n\t"
    "mulsu %B1, %A2 \n\t"
    "movw %A0, r0 \n\t"
    "mul %A1, %A2 \n\t"
    "add %A0, r1 \n\t"
    "adc %B0, r26 \n\t"
    "clr r1 \n\t"
    : "=&r" (resultado)
    : "a" (valor), "a" (ganancia)
    : "r26"
  );
  return resultado;
}

static inline __attribute__((always_inline)) int16_t aplicarRingMod(int16_t audio) {
  uint8_t mezcla = RING_MIX;
  if (!mezcla || !ringIncrement) {
    return audio;
  }
  ringPhase += ringIncrement;
  int8_t modulador =
      (int16_t)pgm_read_byte_near(sinetable + (ringPhase >> 8)) - 128;
  int16_t ring = (audio * modulador) >> 7;
  return audio + multiplicarQ8(ring - audio, mezcla);
}

static inline __attribute__((always_inline)) int16_t aplicarFuzz(int16_t audio) {
  uint8_t drive = FUZZ_DRIVE;
  uint8_t mezcla = FUZZ_MIX;
  if (!drive || !mezcla) {
    return audio;
  }

  int16_t procesado = audio * (1U + (drive >> 4));
  uint8_t tipo = fuzzType;
  if (tipo == FUZZ_FOLD) {
    uint16_t plegado = ((uint16_t)(procesado + 128)) & 0x01FFU;
    if (plegado > 255U) plegado = 511U - plegado;
    procesado = (int16_t)plegado - 128;
  } else {
    if (procesado > 127) procesado = 127;
    if (procesado < -128) procesado = -128;
    if (tipo == FUZZ_BITCRUSH) {
      uint8_t bitsEliminados = 1U + (drive >> 6);
      int16_t mascara = ~((1U << bitsEliminados) - 1U);
      procesado &= mascara;
    }
  }

  return audio + multiplicarQ8(procesado - audio, mezcla);
}

// Arduino invoca setup() desde el core.
// cppcheck-suppress unusedFunction
void setup() {
  // Configuración de pines
  pinMode(PIN_AUDIO_PWM, OUTPUT);
  pinMode(PIN_GATE, OUTPUT);
  pinMode(PIN_BOTON_DCO, INPUT_PULLUP);
  pinMode(PIN_BOTON_LFO, INPUT_PULLUP);
  pinMode(PIN_595_DATOS, OUTPUT);
  pinMode(PIN_595_RELOJ, OUTPUT);
  pinMode(PIN_595_LATCH, OUTPUT);
  digitalWrite(PIN_595_DATOS, LOW);
  digitalWrite(PIN_595_RELOJ, LOW);
  digitalWrite(PIN_595_LATCH, HIGH);
  estado595 = 0;
  actualizar595();
  seleccionarCanalMux(0);

  for (uint8_t i = 0; i < CANTIDAD_VOCES; i++) {
    OSCNOTES[i] = NOTA_LIBRE;
    OSCNOTECOUNTS[i] = 0;
    OSCNOTESUSTAINED[i] = false;
  }
  limpiarNotasArp();
  
  // Configuración de timers e interrupciones
  cli();  // Deshabilitar interrupciones
  
  // Configurar Timer1 (audio principal)
  // COM1A/COM1B quedan desactivados: D10 pertenece exclusivamente al gate.
  TCCR1A = 0;
  TCCR1B = _BV(WGM12) | _BV(CS10);
  TCNT1 = 0;
  OCR1A = AUDIO_OCR_MIN_ORIGINAL_FM;
  TIFR1 = _BV(OCF1A);
  TIMSK1 = _BV(OCIE1A);
  
  // Configurar Timer0 (LFO)
  TCCR0A = 0;
  TCCR0B = 0;
  TCNT0 = 0;
  OCR0A = TIMER0_TOP;
  TCCR0A |= (1 << WGM01);
  TCCR0B = _BV(CS01) | _BV(CS00);
  // Timer0 queda dedicado al control; millis()/micros() no se usan en el firmware.
  TIFR0 = _BV(OCF0A) | _BV(TOV0);
  TIMSK0 = _BV(OCIE0A);
  
  // Configurar Timer2 (PWM de audio)
  ASSR &= ~(_BV(EXCLK) | _BV(AS2));
  TCCR2A = _BV(COM2A1) | _BV(WGM21) | _BV(WGM20);
  TCCR2B = _BV(CS20);
  TCNT2 = 0;
  OCR2A = 128;
  
  // Configurar ADC
  ADCSRA &= ~PS_128;
  ADCSRA |= PS_128;
  ADMUX = _BV(REFS0) | ADC_DETUNE;
  DIDR0 = _BV(ADC0D) | _BV(ADC1D) | _BV(ADC2D) |
          _BV(ADC3D) | _BV(ADC4D) | _BV(ADC5D);
  sbi(ADCSRA, ADSC);
  
  // Configurar pines DIP switch
  pinMode(DIP_SW1, INPUT_PULLUP);
  pinMode(DIP_SW2, INPUT_PULLUP);
  pinMode(DIP_SW3, INPUT_PULLUP);
  pinMode(DIP_SW4, INPUT_PULLUP);
  
  // Inicializar MIDI
  MIDI_CHANNEL = ReadDipSwitch();
  configurarMIDI();
  actualizarIncrementoRing();
  actualizarTemporizacionArp();

  // Activar interrupciones sólo cuando todos los periféricos estén listos.
  sei();
}

// Arduino invoca loop() desde el core.
// cppcheck-suppress unusedFunction
void loop() {
  uint8_t MUX = ADC_DETUNE;
  bool repetirConversionMux = false;
  
  while (1) {
    // Drenar la UART antes del control evita perder ráfagas MIDI bajo carga DCO.
    while (Serial.available() > 0) {
      if (activeSensingArmado) {
        activeSensingUltimaActividad = leerContadorCiclos();
      }
      MIDI.read();
    }
    procesarTicksArpInternos();
    digitalWrite(PIN_GATE, TRIG);
    uint8_t buttonD2 = digitalRead(PIN_BOTON_DCO);
    uint8_t buttonD3 = digitalRead(PIN_BOTON_LFO);
    uint32_t tiempo_actual = leerContadorCiclos();
    if (activeSensingArmado &&
        intervaloCumplido(
            tiempo_actual, activeSensingUltimaActividad,
            ACTIVE_SENSING_TIMEOUT_TICKS)) {
      activeSensingArmado = false;
      sustainPedalActivo = false;
      allNotesOff();
      limpiarNotasArp();
    }
    if (arpExternalClock &&
        intervaloCumplido(
            tiempo_actual, arpLastMidiClockTime, ARP_TIMEOUT_CLOCK_TICKS)) {
      arpExternalClock = false;
      reiniciarSecuenciaArp(
          !arpTransportStopped && arpMode != ARP_OFF && arpHeldCount != 0U);
    }
    
    // Secuencia de LED para indicar el canal MIDI.
    if (ledSequenceActive) {
      if ((tiempo_actual - ledSequenceLastTime) >= PARPADEO_CANAL_TICKS) {
        escribirSalida595(BIT_LED_LFO, !leerSalida595(BIT_LED_LFO));
        
        if (leerSalida595(BIT_LED_LFO) == LOW) {
          ledSequenceCount++;
          if (ledSequenceCount >= ledSequenceTotalBlinks) {
            ledSequenceActive = false;
            escribirSalida595(BIT_LED_LFO, LOW);
          }
        }
        
        ledSequenceLastTime = tiempo_actual;
      }
    }
    
    if (!ledSequenceActive) {
      bool pulsacionDco =
          detectarPulsacion(buttonD2, prevButtonStateDCO, tiempo_actual,
                            lastButtonD2Time);
      bool pulsacionLfo =
          detectarPulsacion(buttonD3, prevButtonState, tiempo_actual,
                            lastButtonD3Time);

      if (pulsacionDco || pulsacionLfo) {
        if (mode == BPM) {
          mode = NORMAL;
          reiniciarTemporizacionTempo();
          tempoLedState = false;
          cancelarParpadeosForma();
        }
        lastActivityTime = tiempo_actual;

        if (pulsacionDco) {
          uint8_t nuevaForma =
              (dcoWaveformType + 1U) % CANTIDAD_ONDAS_DCO;
          cambiarFormaDco(nuevaForma);
          iniciarParpadeoForma(BIT_LED_DCO, nuevaForma + 1U, tiempo_actual);
        }
        if (pulsacionLfo) {
          waveformType = (waveformType + 1U) % CANTIDAD_ONDAS_LFO;
          iniciarParpadeoForma(
              BIT_LED_LFO, waveformType + 1U, tiempo_actual);
        }
      }

      if (mode == BPM) {
        // Control de LEDs según tempo.
        if (tempoLedState && momento_encendido == 0) {
          escribirSalida595(BIT_LED_DCO, HIGH);
          escribirSalida595(BIT_LED_LFO, HIGH);
          momento_encendido = tiempo_actual;
        }
      } else {
        if ((buttonD2 != prevButtonStateDCO) ||
            (buttonD3 != prevButtonState)) {
          lastActivityTime = tiempo_actual;
        }

        actualizarParpadeoForma(
            parpadeoDco, BIT_LED_DCO, tiempo_actual);
        actualizarParpadeoForma(
            parpadeoLfo, BIT_LED_LFO, tiempo_actual);

        // Cambiar a modo BPM después de inactividad y de terminar la indicación.
        if (!hayParpadeoForma() &&
            tiempo_pasado(lastActivityTime, INACTIVIDAD_TICKS)) {
          mode = BPM;
          escribirSalida595(BIT_LED_DCO, LOW);
          escribirSalida595(BIT_LED_LFO, LOW);
        }
      }
    }
    
    // Actualizar estados previos de botones
    prevButtonStateDCO = buttonD2;
    prevButtonState = buttonD3;
    
    // Un único barrido ADC procesa A0-A5 sin mezclar analogRead() con el ADC manual.
    while (bit_is_set(ADCSRA, ADSC));
    uint16_t adcValue = ADC;
    bool avanzarCanalAdc = true;
    if ((MUX == ADC_CONTROLES_MUX) && !repetirConversionMux) {
      // El primer resultado tras seleccionar A4 se descarta para que el
      // condensador de muestreo se estabilice a través del 74HC4051.
      repetirConversionMux = true;
      avanzarCanalAdc = false;
    } else {
      if (MUX == ADC_CONTROLES_MUX) {
        adcValue = filtrarAdc(
            adcValue, adcFiltroMux[canalMuxControles],
            _BV(canalMuxControles), adcMuxInicializado);
      } else {
        adcValue = filtrarAdc(
            adcValue, adcFiltroDirecto[MUX], _BV(MUX),
            adcDirectoInicializado);
      }
      switch (MUX) {
        case ADC_LFO:
          ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            LFO = ((adcValue * 39U) >> 8) << LFO_A_FASE_SHIFT;
          }
          break;
        case ADC_PERIODO: {
          uint16_t periodoMinimo =
              (dcoWaveformType == DCO_ORIGINAL ||
               dcoWaveformType == DCO_FM) ?
              AUDIO_OCR_MIN_ORIGINAL_FM : AUDIO_OCR_MIN_TABLAS_SH;
          ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            samplePeriod = calcularPeriodoAudio(adcValue, periodoMinimo);
          }
          break;
        }
        case ADC_ATTACK:
          ATTACK = pgm_read_byte_near(ATTrates + (adcValue >> 5));
          break;
        case ADC_RELEASE:
          RELEASE = pgm_read_byte_near(RELrates + (adcValue >> 5));
          break;
        case ADC_CONTROLES_MUX:
          switch (canalMuxControles) {
            case MUX_FLANGER:
              FLANGER_MIX = adcValue >> 2;
              break;
            case MUX_PROFUNDIDAD_LFO:
              if (!(controlesRemotos & CONTROL_REMOTO_LFO)) {
                MOD = adcValue >> 2;
              }
              break;
            case MUX_DECAY:
              if (!(controlesRemotos & CONTROL_REMOTO_DECAY)) {
                DECAY = pgm_read_byte_near(RELrates + (adcValue >> 5));
              }
              break;
            case MUX_SUSTAIN:
              if (!(controlesRemotos & CONTROL_REMOTO_SUSTAIN)) {
                SUSTAIN = adcValue >> 2;
              }
              break;
            case MUX_FUZZ:
              if (!(controlesRemotos & CONTROL_REMOTO_FUZZ)) {
                FUZZ_DRIVE = adcValue >> 2;
              }
              break;
            case MUX_RING_MIX:
              if (!(controlesRemotos & CONTROL_REMOTO_RING)) {
                RING_MIX = adcValue >> 2;
              }
              break;
            case MUX_FM_INDEX:
              if (!(controlesRemotos & CONTROL_REMOTO_FM_INDEX)) {
                FM_INDEX = adcValue >> 2;
              }
              break;
            case MUX_ARP_RATE: {
              uint8_t nuevaTasaArp = adcValue >> 2;
              if (nuevaTasaArp != arpRate) {
                arpRate = nuevaTasaArp;
                actualizarTemporizacionArp();
              }
              break;
            }
          }
          canalMuxControles = (canalMuxControles + 1U) & 0x07U;
          seleccionarCanalMux(canalMuxControles);
          repetirConversionMux = false;
          actualizarIndicadoresExpansion();
          break;
        case ADC_DETUNE:
          DETUNE = adcValue >> 3;
          break;
      }
    }
    
    // Actualizar modo GATED según RELEASE
    GATED = (RELEASE == 255) ? 0 : 1;
    
    // Actualizar frecuencias cuando cambia DETUNE
    if (DETUNE != olddetune) {
      olddetune = DETUNE;
      if (dcoWaveformType != DCO_FM) {
        actualizarFrecuenciasActivas();
      }
    }
    
    // Avanzar al siguiente canal MUX
    if (avanzarCanalAdc) {
      MUX++;
      if (MUX > ADC_DETUNE) MUX = ADC_LFO;
    }
    ADMUX = _BV(REFS0) | MUX;
    sbi(ADCSRA, ADSC);  // Iniciar siguiente conversión
    
    // Comprobar si ha cambiado el canal MIDI
    byte newChannel = ReadDipSwitch();
    if (!ledSequenceActive && newChannel != MIDI_CHANNEL) {
      allNotesOff();
      limpiarNotasArp();
      sustainPedalActivo = false;
      arpTransportStopped = false;
      activeSensingArmado = false;
      
      // Reiniciar MIDI con nuevo canal
      MIDI_CHANNEL = newChannel;
      configurarMIDI();
      
      // Iniciar secuencia de parpadeo LED para mostrar canal
      ledSequenceTotalBlinks = MIDI_CHANNEL;
      ledSequenceCount = 0;
      ledSequenceActive = true;
      cancelarParpadeosForma();
      ledSequenceLastTime = tiempo_actual;
      lastActivityTime = tiempo_actual;
      reiniciarTemporizacionTempo();
      tempoLedState = false;
      escribirSalida595(BIT_LED_LFO, HIGH);
    }
    
    // Gestionar tiempo de pulso LED para indicación de tempo
    if (!ledSequenceActive && momento_encendido &&
        tiempo_pasado(momento_encendido, duracion_pulso)) {
      escribirSalida595(BIT_LED_DCO, LOW);
      escribirSalida595(BIT_LED_LFO, LOW);
      momento_encendido = 0;
      
      // Actualizar estado LED de tempo
      if (mode == BPM) {
        tempoLedState = false;
      }
    }
    
  }
}

// Interrupción Timer1 - Procesamiento de audio principal
ISR(TIMER1_COMPA_vect) {
  asm volatile ("" ::: "memory");
  uint8_t tipoDco = dcoWaveformType;
  // Programar primero el siguiente período evita perder la comparación si
  // Timer0 retrasó brevemente la entrada a esta interrupción.
  uint16_t siguientePeriodo =
      (int16_t)samplePeriod - (int16_t)lfoPitchOffset;
  uint16_t periodoMinimo =
      (tipoDco == DCO_ORIGINAL || tipoDco == DCO_FM) ?
      AUDIO_OCR_MIN_ORIGINAL_FM : AUDIO_OCR_MIN_TABLAS_SH;
  OCR1A = (siguientePeriodo < periodoMinimo) ?
      periodoMinimo : siguientePeriodo;
  int16_t audio;

  if (tipoDco == DCO_ORIGINAL) {
    // Ocho integradores pueden superar el rango bipolar de 8 bits.
    audio = generarDcoOriginal() >> 1;
  } else if (tipoDco == DCO_SAMPLE_HOLD) {
    audio = generarDcoAlternativo<true>();
  } else if (tipoDco == DCO_FM) {
    audio = generarDcoFm();
  } else {
    audio = generarDcoAlternativo<false>();
  }
  if (audio > 127) audio = 127;
  if (audio < -128) audio = -128;
  
  // Procesamiento de línea de retardo modulada (flanger/chorus).
  writepointer++;
  delayline[writepointer] = audio;
  uint8_t readpointer = writepointer - lfoval2;
  int8_t delayed = delayline[readpointer];
  uint8_t mezclaFlanger = FLANGER_MIX;
  audio += multiplicarQ8(delayed - audio, mezclaFlanger);
  audio = aplicarRingMod(audio);
  audio = aplicarFuzz(audio);
  if (audio > 127) audio = 127;
  if (audio < -128) audio = -128;
  
  // Calcular salida final
  int16_t env = multiplicarQ8(audio, volume);
  int16_t salidaPwm = 128 + env;
  if (salidaPwm > 255) salidaPwm = 255;
  if (salidaPwm < 0) salidaPwm = 0;
  OCR2A = salidaPwm;
  
}

// Timer1 puede interrumpir este bloque: sólo comparte valores de 8 bits con audio.
ISR(TIMER0_COMPA_vect, ISR_NOBLOCK) {
  uint16_t faseAnterior = lfocounter;
  lfocounter += LFO;
  
  // Las cinco formas periódicas comparten las tablas usadas por el DCO.
  uint8_t currentWaveType = waveformType;
  uint8_t valorLfo;
  const uint8_t* tabla = nullptr;
  if (currentWaveType == ONDA_SAMPLE_HOLD) {
    if (lfocounter < faseAnterior) {
      sampleHoldValue = (sampleHoldValue * 13U + (lfocounter & 0xFFU)) & 0xFFU;
      lfoval2 = (lfoval2 * 17U + (lfocounter >> 8)) & 0xFFU;
    }
    valorLfo = sampleHoldValue;
  } else {
    tabla = seleccionarTabla(currentWaveType);
    valorLfo = pgm_read_byte_near(tabla + (lfocounter >> 8));
  }
  int16_t productoLfo =
      ((int16_t)valorLfo * 2 - 255) * MOD;
  // Redondear hacia cero mantiene centradas las formas simétricas.
  if (productoLfo < 0) productoLfo += 1023;
  lfoPitchOffset = productoLfo >> 10;
  if (arpPendingInternalTicks != 0xFFU) {
    arpPendingInternalTicks++;
  }
  actualizarEnvolvente();

  static uint8_t divisorControl = 0;
  if (++divisorControl < TIMER0_TICKS_POR_CONTROL) {
    return;
  }
  divisorControl = 0;
  contador_ciclos++;
  lfocounter2++;
  if (tabla) {
    lfoval2 = pgm_read_byte_near(tabla + lfocounter2);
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

uint16_t calcularIncrementoDco(uint32_t frecuencia) {
  uint32_t incremento =
      (frecuencia + FREQ_REDONDEO) >> FREQ_A_FASE_SHIFT;
  return plegarIncrementoNyquist(incremento);
}

uint8_t seleccionarBancoDco(uint16_t incremento) {
  for (uint8_t banco = 0; banco < (DCO_BAND_COUNT - 1U); banco++) {
    if (incremento <= pgm_read_word_near(dcoBandMaxIncrement + banco)) {
      return banco;
    }
  }
  return DCO_BAND_COUNT - 1U;
}

const uint8_t* seleccionarTablaDco(uint8_t tipoDco, uint16_t incremento) {
  if (tipoDco == DCO_SENO) {
    return sinetable;
  }

  uint8_t banco = seleccionarBancoDco(incremento);
  switch (tipoDco) {
    case DCO_TRIANGULO:
      return dcoTriangleBanks[banco];
    case DCO_CUADRADA:
      return dcoSquareBanks[banco];
    case DCO_SIERRA:
      return dcoSawBanks[banco];
    case DCO_SIERRA_INVERSA:
      return dcoReverseSawBanks[banco];
    default:
      return sinetable;
  }
}

void cambiarFormaDco(uint8_t nuevaForma) {
  if ((nuevaForma >= DCO_PRIMERA_TABLA) &&
      (nuevaForma < DCO_SAMPLE_HOLD)) {
    // Publicar cada puntero completo antes de activar el nuevo modo.
    for (uint8_t i = 0; i < CANTIDAD_OSCILADORES; i++) {
      const uint8_t* tabla = seleccionarTablaDco(nuevaForma, FREQ[i]);
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        dcoTables[i] = tabla;
      }
    }
  }
  dcoWaveformType = nuevaForma;
  siguienteVozRobada = 0;
  if (nuevaForma == DCO_FM) {
    for (uint8_t i = 0; i < CANTIDAD_VOCES_FM; i++) {
      fmFeedbackState[i] = 0;
    }
    for (uint8_t i = CANTIDAD_VOCES_FM; i < CANTIDAD_VOCES; i++) {
      OSCNOTES[i] = NOTA_LIBRE;
      OSCNOTECOUNTS[i] = 0;
      OSCNOTESUSTAINED[i] = false;
      apagarFrecuenciasVoz(i);
    }
    if (!hayNotasActivas()) {
      TRIG = 0;
    }
  }
  actualizarFrecuenciasActivas();
  actualizarIndicadoresExpansion();
}

void escribirFrecuenciasVoz(uint8_t voz, uint32_t frecuencia) {
  uint8_t indice = voz << 1;
  uint32_t frecuenciaDetune = frecuencia + ((frecuencia / 50U) * DETUNE / 127U);
  uint32_t incrementoConBend =
      ((frecuencia + FREQ_REDONDEO) >> FREQ_A_FASE_SHIFT) *
      (uint32_t)pitchBendFactorQ15;
  uint32_t incrementoDetuneConBend =
      ((frecuenciaDetune + FREQ_REDONDEO) >> FREQ_A_FASE_SHIFT) *
      (uint32_t)pitchBendFactorQ15;
  uint16_t incremento =
      plegarIncrementoNyquist((incrementoConBend + 16384UL) >> 15);
  uint8_t tipoDco = dcoWaveformType;
  uint16_t incrementoSecundario;
  if (tipoDco == DCO_FM) {
    uint32_t incrementoMod = ((uint32_t)incremento * fmRatioQ8) >> 8;
    incrementoSecundario = plegarIncrementoNyquist(incrementoMod);
  } else {
    incrementoSecundario = plegarIncrementoNyquist(
        (incrementoDetuneConBend + 16384UL) >> 15);
  }
  const uint8_t* tabla = nullptr;
  const uint8_t* tablaDetune = nullptr;
  if ((tipoDco >= DCO_PRIMERA_TABLA) && (tipoDco < DCO_SAMPLE_HOLD)) {
    tabla = seleccionarTablaDco(tipoDco, incremento);
    tablaDetune = seleccionarTablaDco(tipoDco, incrementoSecundario);
  }
  uint8_t offsetPrincipal = calcularOffsetDcOriginal(incremento);
  uint8_t offsetSecundario = calcularOffsetDcOriginal(incrementoSecundario);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    FREQ[indice] = incremento;
    FREQ[indice | 1U] = incrementoSecundario;
    dcoDcOffsets[indice] = offsetPrincipal;
    dcoDcOffsets[indice | 1U] = offsetSecundario;
    if (tabla) {
      dcoTables[indice] = tabla;
      dcoTables[indice | 1U] = tablaDetune;
    }
  }
}

void apagarFrecuenciasVoz(uint8_t voz) {
  uint8_t indice = voz << 1;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    FREQ[indice] = 0;
    FREQ[indice | 1U] = 0;
    dcoDcOffsets[indice] = 0;
    dcoDcOffsets[indice | 1U] = 0;
  }
}

void apagarTodasLasFrecuencias() {
  // Los 16 bytes caben en una sección crítica breve y coherente.
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    for (uint8_t i = 0; i < CANTIDAD_OSCILADORES; i++) {
      FREQ[i] = 0;
      dcoDcOffsets[i] = 0;
    }
  }
}

void actualizarFrecuenciasActivas() {
  for (uint8_t i = 0; i < CANTIDAD_VOCES; i++) {
    if (OSCNOTES[i] != NOTA_LIBRE) {
      escribirFrecuenciasVoz(i, MIDI2FREQ(OSCNOTES[i]));
    }
  }
}

void actualizarRatioFm(uint8_t valor) {
  uint8_t indice = valor >> 3;
  fmRatioQ8 = pgm_read_word_near(FMRatiosQ8 + indice);
  if (dcoWaveformType == DCO_FM) {
    actualizarFrecuenciasActivas();
  }
}

void actualizarIncrementoRing() {
  uint16_t incremento = calcularIncrementoDco(MIDI2FREQ(ringMidiNote));
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ringIncrement = incremento;
  }
}

void restablecerControladores(bool reinicioSistema) {
  if (sustainPedalActivo) liberarSustain();
  sustainPedalActivo = false;
  MOD = 0;
  DECAY = 32;
  SUSTAIN = 192;
  FM_INDEX = 0;
  fmRatioQ8 = 256U;
  fmFeedback = 0;
  fmAlgorithm = FM_ALGORITMO_FM;
  FUZZ_DRIVE = 0;
  FUZZ_MIX = 255;
  fuzzType = FUZZ_HARD;
  RING_MIX = 0;
  ringMidiNote = 57;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ringPhase = 0;
  }
  pitchBendFactorQ15 = 32768U;
  modoRetriggerAdsr = 0;
  arpDivision = 3;
  arpGate = 96;
  arpOctaves = 1;
  controlesRemotos = 0;
  if (reinicioSistema) {
    DETUNE = 0;
    olddetune = DETUNE;
    ATTACK = 1;
    RELEASE = 1;
    FLANGER_MIX = 0;
    GATED = 1;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      LFO = LFO_INCREMENTO_INICIAL;
      samplePeriod =
          (dcoWaveformType == DCO_ORIGINAL || dcoWaveformType == DCO_FM) ?
          AUDIO_OCR_MIN_ORIGINAL_FM : AUDIO_OCR_MIN_TABLAS_SH;
    }
  }
  for (uint8_t i = 0; i < CANTIDAD_VOCES_FM; i++) {
    fmFeedbackState[i] = 0;
  }
  actualizarIncrementoRing();
  actualizarFrecuenciasActivas();
  actualizarTemporizacionArp();
  actualizarIndicadoresExpansion();
}

void liberarSustain() {
  sustainPedalActivo = false;
  uint8_t vocesLiberadas = 0;
  for (uint8_t i = 0; i < CANTIDAD_VOCES; i++) {
    if (OSCNOTESUSTAINED[i]) {
      OSCNOTESUSTAINED[i] = false;
      OSCNOTES[i] = NOTA_LIBRE;
      OSCNOTECOUNTS[i] = 0;
      vocesLiberadas |= _BV(i);
    }
  }
  bool quedanNotas = hayNotasActivas();
  if (!GATED || quedanNotas) {
    for (uint8_t i = 0; i < CANTIDAD_VOCES; i++) {
      if (vocesLiberadas & _BV(i)) apagarFrecuenciasVoz(i);
    }
  }
  if (!quedanNotas && vocesLiberadas) {
    TRIG = 0;
  }

  bool quitarNotasArp = liberarSustainDeEstadoArp(
      arpHeldNotes, arpHeldVelocities, arpHeldCounts, arpHeldReleased,
      arpHeldCount, ARP_NOTA_LIBRE);
  if (quitarNotasArp) {
    reiniciarSecuenciaArp(arpHeldCount != 0U);
  }
}

bool hayNotasActivas() {
  return hayVocesActivas(OSCNOTES, CANTIDAD_VOCES, NOTA_LIBRE);
}

void solicitarRetriggerEnvolvente(bool primeraNota) {
  if (modoRetriggerAdsr >= 2U) {
    solicitudRetrigger = 2U;
  } else if (primeraNota || modoRetriggerAdsr == 1U) {
    solicitudRetrigger = 1U;
  }
}

void actualizarEnvolvente() {
  uint8_t retrigger = solicitudRetrigger;
  if (retrigger) solicitudRetrigger = 0;
  ResultadoEnvolvente resultado = avanzarEnvolventeQ8(
      envelopeLevelQ8, estadoEnvolvente, TRIG, retrigger, envelopePeak,
      ATTACK, DECAY, SUSTAIN, RELEASE);
  envelopeLevelQ8 = resultado.nivelQ8;
  volume = resultado.nivelQ8 >> 8;
  estadoEnvolvente = resultado.estado;
  if (resultado.apagarFrecuencias) apagarTodasLasFrecuencias();
}

void actualizarTemporizacionArp() {
  uint16_t bpm = 40U + ((uint16_t)arpRate * 200U) / 255U;
  uint8_t clocks = pgm_read_byte_near(
      ARPClocksPorPaso + min(arpDivision, (uint8_t)5U));
  // 976,5625 ticks/s * 60 s / 24 clocks por negra = 2441,40625.
  uint32_t ticks = (2441UL * clocks + (bpm >> 1)) / bpm;
  if (ticks < 2U) ticks = 2U;
  arpInternalStepTicks = ticks;
  uint16_t gateTicks = ((uint32_t)ticks * arpGate) / 127U;
  arpInternalGateTicks = max((uint16_t)1U, gateTicks);
}

void limpiarNotasArp() {
  arpCurrentNote = ARP_NOTA_LIBRE;
  arpPosition = 0;
  arpDirection = 1;
  limpiarEstadoNotasArp(
      arpHeldNotes, arpHeldVelocities, arpHeldCounts, arpHeldReleased,
      arpHeldCount, ARP_MAX_NOTAS, ARP_NOTA_LIBRE);
}

void silenciarNotaArp() {
  if (arpCurrentNote != ARP_NOTA_LIBRE) {
    // El sustain conserva las teclas de entrada, no el gate interno de cada paso.
    procesarNotaSintetizador(midi::NoteOff, arpCurrentNote, 0, false);
    arpCurrentNote = ARP_NOTA_LIBRE;
  }
}

void avanzarArpegiador() {
  silenciarNotaArp();
  if (arpMode == ARP_OFF || arpTransportStopped || !arpHeldCount) {
    return;
  }

  uint8_t octavas = constrain(arpOctaves, 1U, 4U);
  uint8_t total = arpHeldCount * octavas;
  uint8_t posicionSecuencia;
  if (arpMode == ARP_RANDOM) {
    arpRandomState = arpRandomState * 17U + 43U;
    posicionSecuencia = arpRandomState % total;
  } else if (arpMode == ARP_DOWN) {
    posicionSecuencia = total - 1U - (arpPosition % total);
    arpPosition = (arpPosition + 1U) % total;
  } else if (arpMode == ARP_UP_DOWN) {
    if (arpPosition >= total) arpPosition = total - 1U;
    posicionSecuencia = arpPosition;
    if (total > 1U) {
      if (arpDirection > 0) {
        if ((arpPosition + 1U) >= total) {
          arpDirection = -1;
          arpPosition--;
        } else {
          arpPosition++;
        }
      } else if (!arpPosition) {
        arpDirection = 1;
        arpPosition++;
      } else {
        arpPosition--;
      }
    }
  } else if (arpMode == ARP_UP) {
    posicionSecuencia = arpPosition % total;
    arpPosition = (arpPosition + 1U) % total;
  } else {
    arpMode = ARP_UP;
    posicionSecuencia = 0;
    arpPosition = (total > 1U) ? 1U : 0U;
  }

  uint8_t indiceNota = posicionSecuencia % arpHeldCount;
  uint8_t octava = posicionSecuencia / arpHeldCount;
  uint16_t notaExtendida = arpHeldNotes[indiceNota] + 12U * octava;
  while (notaExtendida > 127U) notaExtendida -= 12U;
  arpCurrentNote = notaExtendida;
  procesarNotaSintetizador(
      midi::NoteOn, arpCurrentNote, arpHeldVelocities[indiceNota], false);
  arpInternalStepCounter = 0;
  arpInternalGateCounter = 0;
  arpExternalStepCounter = 0;
  arpExternalGateCounter = 0;
}

void reiniciarSecuenciaArp(bool reproducir) {
  silenciarNotaArp();
  arpPosition = 0;
  arpDirection = 1;
  arpInternalStepCounter = 0;
  arpInternalGateCounter = 0;
  arpExternalStepCounter = 0;
  arpExternalGateCounter = 0;
  if (reproducir && arpHeldCount) {
    avanzarArpegiador();
  }
}

void agregarNotaArp(uint8_t note, uint8_t velocity) {
  bool estabaDetenido = arpTransportStopped;
  ResultadoAgregarNotaArp resultado = agregarNotaAEstadoArp(
      note, velocity, arpHeldNotes, arpHeldVelocities, arpHeldCounts,
      arpHeldReleased, arpHeldCount, ARP_MAX_NOTAS);
  if (resultado == ARP_AGREGAR_SIN_ESPACIO) return;
  arpTransportStopped = false;
  if (debeReiniciarArpAlAgregar(estabaDetenido, resultado)) {
    reiniciarSecuenciaArp(true);
  }
}

void quitarNotaArp(uint8_t note) {
  ResultadoQuitarNotaArp resultado = quitarNotaDeEstadoArp(
      note, sustainPedalActivo, arpHeldNotes, arpHeldVelocities,
      arpHeldCounts, arpHeldReleased, arpHeldCount, ARP_NOTA_LIBRE);
  if (resultado == ARP_QUITAR_ULTIMA) {
    silenciarNotaArp();
  } else if (resultado == ARP_QUITAR_ELIMINADA) {
    reiniciarSecuenciaArp(true);
  }
}

void procesarTickArp(bool relojExterno) {
  if (arpMode == ARP_OFF || arpTransportStopped || !arpHeldCount) {
    return;
  }

  if (relojExterno) {
    uint8_t clocks =
        pgm_read_byte_near(ARPClocksPorPaso + min(arpDivision, (uint8_t)5U));
    uint8_t gateClocks = max(
        (uint8_t)1U, (uint8_t)(((uint16_t)clocks * arpGate) / 127U));
    if (arpCurrentNote != ARP_NOTA_LIBRE &&
        ++arpExternalGateCounter >= gateClocks) {
      silenciarNotaArp();
    }
    if (++arpExternalStepCounter >= clocks) {
      avanzarArpegiador();
    }
  } else {
    if (arpCurrentNote != ARP_NOTA_LIBRE &&
        ++arpInternalGateCounter >= arpInternalGateTicks) {
      silenciarNotaArp();
    }
    if (++arpInternalStepCounter >= arpInternalStepTicks) {
      avanzarArpegiador();
    }
  }
}

void procesarTicksArpInternos() {
  uint8_t ticks;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ticks = arpPendingInternalTicks;
    arpPendingInternalTicks = 0;
  }
  if (arpExternalClock || arpTransportStopped || arpMode == ARP_OFF) {
    return;
  }
  while (ticks--) {
    procesarTickArp(false);
  }
}

// Convertir nota MIDI a frecuencia
uint32_t MIDI2FREQ(byte note) {
  uint8_t key = note % 12;
  uint32_t frecuenciaBase = pgm_read_dword_near(NOTES + key);
  if (note < 36) {
    uint8_t octave_shift = 0;
    if (note <= 23) octave_shift = 1;       // 12-23: down 1 octave
    if (note <= 11) octave_shift = 2;       // 0-11: down 2 octaves
    return (frecuenciaBase >> (1 + octave_shift));
}
if (note > 47) {
    uint8_t octave_shift = 1;
    if (note >= 60) octave_shift = 2;       // 60-71: up 2 octaves
    if (note >= 72) octave_shift = 3;       // 72-83: up 3 octaves
    if (note >= 84) octave_shift = 4;       // 84-95: up 4 octaves
    if (note >= 96) octave_shift = 5;       // 96-107: up 5 octaves
    if (note >= 108) octave_shift = 6;      // 108-119: up 6 octaves
    if (note >= 120) octave_shift = 7;      // 120-127: up 7 octaves
    return (frecuenciaBase << octave_shift);
}
  return frecuenciaBase;
}

void handleMIDINOTE(midi::MidiType message, uint8_t note, uint8_t vel) {
  if ((!vel) && (message == midi::NoteOn)) message = midi::NoteOff;
  if (arpMode != ARP_OFF) {
    if (message == midi::NoteOn) {
      agregarNotaArp(note, vel);
    } else if (message == midi::NoteOff) {
      quitarNotaArp(note);
    }
    return;
  }
  procesarNotaSintetizador(message, note, vel, true);
}

void procesarNotaSintetizador(midi::MidiType message, uint8_t note, uint8_t vel,
                              bool respetarSustain) {
  uint8_t i;

  // Manejo de Note Off
  if (message == midi::NoteOff) {
    ResultadoLiberacionVoces resultado = liberarNotaEnVoces(
        note, respetarSustain, sustainPedalActivo, OSCNOTES, OSCNOTECOUNTS,
        OSCNOTESUSTAINED, CANTIDAD_VOCES, NOTA_LIBRE);
    // Con una envolvente global sólo la última nota puede conservar una cola:
    // las voces liberadas mientras otras siguen pulsadas deben dejar de sonar.
    if (!GATED || resultado.quedanNotas) {
      for (i = 0; i < CANTIDAD_VOCES; i++) {
        if (resultado.mascaraLiberada & _BV(i)) {
          apagarFrecuenciasVoz(i);
        }
      }
    }
    if (!resultado.quedanNotas) {
      TRIG = 0;
    }
    return;
  }
  
  // Note On
  if (message == midi::NoteOn) {
    bool primeraNota = !hayNotasActivas();
    envelopePeak = (vel << 1) | (vel >> 6);
    uint8_t limiteVoces =
        (dcoWaveformType == DCO_FM) ? CANTIDAD_VOCES_FM : CANTIDAD_VOCES;
    // Si es la primera nota y GATED está activo, limpiar frecuencias
    // Esto es crítico para evitar interacciones extrañas entre notas nuevas
    if ((!TRIG) && (GATED)) {
      apagarTodasLasFrecuencias();
    }
    
    // Actualizar una nota repetida sin asignar otra voz.
    ResultadoNotaRepetida repetida = registrarNotaRepetida(
        note, limiteVoces, OSCNOTES, OSCNOTECOUNTS, OSCNOTESUSTAINED);
    if (repetida.voz >= 0) {
      escribirFrecuenciasVoz(repetida.voz, MIDI2FREQ(note));
      solicitarRetriggerEnvolvente(primeraNota || repetida.reactivada);
      TRIG = 1;
      return;
    }
    
    // Buscar una voz libre.
    for (i = 0; i < limiteVoces; i++) {
      if (OSCNOTES[i] == NOTA_LIBRE) {
        escribirFrecuenciasVoz(i, MIDI2FREQ(note));
        OSCNOTES[i] = note;
        OSCNOTECOUNTS[i] = 1;
        OSCNOTESUSTAINED[i] = false;
        siguienteVozRobada = (i + 1U) % limiteVoces;
        if (dcoWaveformType == DCO_FM && i < CANTIDAD_VOCES_FM) {
          fmFeedbackState[i] = 0;
        }
        solicitarRetriggerEnvolvente(primeraNota);
        TRIG = 1;
        return;
      }
    }

    // Repartir el voice stealing para no castigar siempre la primera voz.
    uint8_t vozRobada =
        elegirVozParaRobar(siguienteVozRobada, limiteVoces);
    escribirFrecuenciasVoz(vozRobada, MIDI2FREQ(note));
    OSCNOTES[vozRobada] = note;
    OSCNOTECOUNTS[vozRobada] = 1;
    OSCNOTESUSTAINED[vozRobada] = false;
    if (dcoWaveformType == DCO_FM) fmFeedbackState[vozRobada] = 0;
    solicitarRetriggerEnvolvente(primeraNota);
    TRIG = 1;
  }
}

// Manejadores de eventos MIDI
void midiNoteOffHandler(byte, byte note, byte) {
  handleMIDINOTE(midi::NoteOff, note, 0);
}

void midiNoteOnHandler(byte, byte note, byte velocity) {
  handleMIDINOTE(midi::NoteOn, note, velocity);
}

void handlePitchBend(byte, int bend) {
  pitchBendFactorQ15 = calcularFactorPitchBendQ15(bend);
  actualizarFrecuenciasActivas();
}

void handleActiveSensing() {
  activeSensingArmado = true;
  activeSensingUltimaActividad = leerContadorCiclos();
}

void handleControlChange(byte, byte control, byte value) {
  switch (control) {
    case CC_MOD_WHEEL:
      MOD = (value << 1) | (value >> 6);
      controlesRemotos |= CONTROL_REMOTO_LFO;
      break;
    case CC_DCO_FORMA:
      cambiarFormaDco(((uint16_t)value * CANTIDAD_ONDAS_DCO) >> 7);
      break;
    case CC_LFO_FORMA:
      waveformType = ((uint16_t)value * CANTIDAD_ONDAS_LFO) >> 7;
      break;
    case CC_FM_RATIO:
      actualizarRatioFm(value);
      break;
    case CC_FM_FEEDBACK:
      fmFeedback = value;
      break;
    case CC_FM_ALGORITMO:
      fmAlgorithm = ((uint16_t)value * CANTIDAD_ALGORITMOS_FM) >> 7;
      break;
    case CC_FUZZ_TIPO:
      fuzzType = ((uint16_t)value * CANTIDAD_TIPOS_FUZZ) >> 7;
      break;
    case CC_FUZZ_DRIVE:
      FUZZ_DRIVE = (value << 1) | (value >> 6);
      controlesRemotos |= CONTROL_REMOTO_FUZZ;
      actualizarIndicadoresExpansion();
      break;
    case CC_FUZZ_MIX:
      FUZZ_MIX = (value << 1) | (value >> 6);
      break;
    case CC_RING_NOTA:
      ringMidiNote = value;
      actualizarIncrementoRing();
      break;
    case CC_RING_MIX:
      RING_MIX = (value << 1) | (value >> 6);
      controlesRemotos |= CONTROL_REMOTO_RING;
      actualizarIndicadoresExpansion();
      break;
    case CC_DECAY:
      DECAY = pgm_read_byte_near(RELrates + (value >> 2));
      controlesRemotos |= CONTROL_REMOTO_DECAY;
      break;
    case CC_SUSTAIN:
      SUSTAIN = (value << 1) | (value >> 6);
      controlesRemotos |= CONTROL_REMOTO_SUSTAIN;
      break;
    case CC_ARP_MODO: {
      uint8_t nuevoModo = ((uint16_t)value * CANTIDAD_MODOS_ARP) >> 7;
      if (nuevoModo != arpMode) {
        allNotesOff();
        limpiarNotasArp();
        arpMode = nuevoModo;
        arpTransportStopped = false;
        actualizarIndicadoresExpansion();
      }
      break;
    }
    case CC_ARP_DIVISION:
      arpDivision = ((uint16_t)value * 6U) >> 7;
      actualizarTemporizacionArp();
      reiniciarSecuenciaArp(arpHeldCount != 0U);
      break;
    case CC_ARP_GATE:
      arpGate = max((uint8_t)1U, value);
      actualizarTemporizacionArp();
      break;
    case CC_ARP_OCTAVAS:
      arpOctaves = 1U + (value >> 5);
      reiniciarSecuenciaArp(arpHeldCount != 0U);
      break;
    case CC_ADSR_RETRIGGER:
      modoRetriggerAdsr = ((uint16_t)value * 3U) >> 7;
      break;
    case CC_FM_INDEX:
      FM_INDEX = (value << 1) | (value >> 6);
      controlesRemotos |= CONTROL_REMOTO_FM_INDEX;
      break;
    case CC_SUSTAIN_PEDAL:
      if (value >= 64U) {
        sustainPedalActivo = true;
      } else if (sustainPedalActivo) {
        liberarSustain();
      }
      break;
    case 120:  // All Sound Off
      allNotesOff();
      limpiarNotasArp();
      break;
    case 121:  // Reset All Controllers
      restablecerControladores(false);
      break;
    case 123:  // All Notes Off
      if (arpMode != ARP_OFF && sustainPedalActivo) {
        sostenerTodasLasNotasArp(
            arpHeldCounts, arpHeldReleased, arpHeldCount);
        break;
      }
      if (arpMode != ARP_OFF) {
        reiniciarSecuenciaArp(false);
        limpiarNotasArp();
        break;
      }
      {
        ResultadoLiberacionVoces resultado = liberarTodasLasVoces(
            sustainPedalActivo, OSCNOTES, OSCNOTECOUNTS, OSCNOTESUSTAINED,
            CANTIDAD_VOCES, NOTA_LIBRE);
        if (!resultado.quedanNotas) {
          if (!GATED) apagarTodasLasFrecuencias();
          TRIG = 0;
        }
      }
      break;
  }
}

void allNotesOff() {
  apagarTodasLasFrecuencias();
  for (uint8_t i = 0; i < CANTIDAD_VOCES; i++) {
    OSCNOTES[i] = NOTA_LIBRE;
    OSCNOTECOUNTS[i] = 0;
    OSCNOTESUSTAINED[i] = false;
  }
  siguienteVozRobada = 0;
  TRIG = 0;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    volume = 0;
    envelopeLevelQ8 = 0;
    envelopePeak = 255;
    estadoEnvolvente = ENV_IDLE;
    solicitudRetrigger = 0;
  }
}

void handleStop() {
  clockCounter = 0;
  reiniciarTemporizacionTempo();
  tempoLedState = false;
  if (mode == BPM && !ledSequenceActive) {
    escribirSalida595(BIT_LED_LFO, tempoLedState);
    escribirSalida595(BIT_LED_DCO, tempoLedState);
  }
  
  // Detener todos los sonidos inmediatamente
  arpExternalClock = false;
  arpTransportStopped = true;
  reiniciarSecuenciaArp(false);
  allNotesOff();
}

void handleStart() {
  clockCounter = 0;  // Empezamos desde cero para contar hacia el primer beat
  reiniciarTemporizacionTempo();
  tempoLedState = false;
  allNotesOff();
  arpExternalClock = true;
  arpTransportStopped = false;
  arpLastMidiClockTime = leerContadorCiclos();
  reiniciarSecuenciaArp(arpHeldCount != 0U);
  
  if (mode == BPM && !ledSequenceActive) {
    tempoLedState = true;
    escribirSalida595(BIT_LED_DCO, HIGH);
    escribirSalida595(BIT_LED_LFO, HIGH);
  }
}

void handleSystemReset() {
  allNotesOff();
  clockCounter = 0;
  reiniciarTemporizacionTempo();
  tempoLedState = false;
  ledSequenceActive = false;
  cancelarParpadeosForma();
  limpiarNotasArp();
  activeSensingArmado = false;
  
  // Resetear parámetros
  waveformType = ONDA_SENO;
  dcoWaveformType = DCO_ORIGINAL;
  arpMode = ARP_OFF;
  arpRate = 102;
  arpExternalClock = false;
  arpTransportStopped = false;
  restablecerControladores(true);
}

void handleContinue() {
  reiniciarTemporizacionTempo();
  tempoLedState = false;
  arpExternalClock = true;
  arpTransportStopped = false;
  arpLastMidiClockTime = leerContadorCiclos();
  reiniciarSecuenciaArp(arpHeldCount != 0U);
  if (mode == BPM && !ledSequenceActive) {
    tempoLedState = true;
    escribirSalida595(BIT_LED_DCO, tempoLedState);
    escribirSalida595(BIT_LED_LFO, tempoLedState);
  }
}

void handleClock() {
  uint32_t tiempo_actual = leerContadorCiclos();
  if (!arpExternalClock) {
    arpExternalStepCounter = 0;
    arpExternalGateCounter = 0;
  }
  arpExternalClock = true;
  arpLastMidiClockTime = tiempo_actual;
  procesarTickArp(true);
  clockCounter++;
  
  if (clockCounter >= MIDI_CLOCKS_POR_NEGRA) {
    clockCounter = 0;
    
    if (mode == BPM && !ledSequenceActive) {
      escribirSalida595(BIT_LED_DCO, HIGH);
      escribirSalida595(BIT_LED_LFO, HIGH);
      momento_encendido = tiempo_actual;
      tempoLedState = true;
      
      if (momento_beat_prev > 0) {
        duracion_pulso = (tiempo_actual - momento_beat_prev) / DIVISOR_PULSO_LED;
        if (duracion_pulso < PULSO_MIN_TICKS) duracion_pulso = PULSO_MIN_TICKS;
        if (duracion_pulso > PULSO_MAX_TICKS) duracion_pulso = PULSO_MAX_TICKS;
      }
      momento_beat_prev = tiempo_actual;
    }
  }
}

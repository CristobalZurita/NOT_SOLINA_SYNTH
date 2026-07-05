#include <unity.h>

#include "arp_state.h"
#include "envelope_state.h"
#include "note_state.h"
#include "synth_math.h"

void setUp() {}
void tearDown() {}

void testNyquistPliegaPorOctavas() {
  TEST_ASSERT_EQUAL_UINT16(32767U, plegarIncrementoNyquist(32767UL));
  TEST_ASSERT_EQUAL_UINT16(16384U, plegarIncrementoNyquist(32768UL));
  TEST_ASSERT_EQUAL_UINT16(16384U, plegarIncrementoNyquist(65536UL));
  TEST_ASSERT_EQUAL_UINT16(25000U, plegarIncrementoNyquist(100000UL));
}

void testIntervalosFuncionanAlDesbordarElContador() {
  TEST_ASSERT_FALSE(intervaloCumplido(3U, 0xFFFFFFFEUL, 6U));
  TEST_ASSERT_TRUE(intervaloCumplido(4U, 0xFFFFFFFEUL, 6U));
}

void testNyquistNoSilenciaIncrementosValidos() {
  for (uint32_t incremento = 1; incremento <= 200000UL; incremento += 97U) {
    uint16_t plegado = plegarIncrementoNyquist(incremento);
    TEST_ASSERT_GREATER_THAN_UINT16(0U, plegado);
    TEST_ASSERT_LESS_THAN_UINT16(32768U, plegado);
  }
}

void testRatiosFmNoSilencianElModuladorEnRangoMidi() {
  const uint16_t ratiosQ8[] = {
    64U, 128U, 256U, 384U, 512U, 640U, 768U, 1024U,
    1280U, 1536U, 1792U, 2048U, 2304U, 3072U, 3840U, 4096U
  };
  for (uint16_t carrier = 45U; carrier < 32768U; carrier += 113U) {
    for (uint8_t i = 0; i < 16U; i++) {
      uint32_t modulador = ((uint32_t)carrier * ratiosQ8[i]) >> 8;
      TEST_ASSERT_GREATER_THAN_UINT16(
          0U, plegarIncrementoNyquist(modulador));
    }
  }
}

void testOffsetDcCubreRegionesSinYConSolapamiento() {
  TEST_ASSERT_EQUAL_UINT8(0U, calcularOffsetDcOriginal(0U));
  TEST_ASSERT_EQUAL_UINT8(2U, calcularOffsetDcOriginal(258U));
  TEST_ASSERT_EQUAL_UINT8(14U, calcularOffsetDcOriginal(2340U));
  TEST_ASSERT_EQUAL_UINT8(15U, calcularOffsetDcOriginal(2341U));
  TEST_ASSERT_EQUAL_UINT8(25U, calcularOffsetDcOriginal(9728U));
  TEST_ASSERT_EQUAL_UINT8(27U, calcularOffsetDcOriginal(32767U));
}

void testPitchBendTieneCentroYRangoDeDosSemitonos() {
  TEST_ASSERT_EQUAL_UINT16(29193U, calcularFactorPitchBendQ15(-8192));
  TEST_ASSERT_EQUAL_UINT16(32768U, calcularFactorPitchBendQ15(0));
  TEST_ASSERT_EQUAL_UINT16(36780U, calcularFactorPitchBendQ15(8191));
}

void testPeriodoAudioUsaTodoElRecorridoSeguroDelPotenciometro() {
  TEST_ASSERT_EQUAL_UINT16(927U, calcularPeriodoAudio(0U, 927U));
  TEST_ASSERT_EQUAL_UINT16(1023U, calcularPeriodoAudio(0U, 1023U));
  TEST_ASSERT_EQUAL_UINT16(1517U, calcularPeriodoAudio(759U, 927U));
  TEST_ASSERT_EQUAL_UINT16(1517U, calcularPeriodoAudio(759U, 1023U));
  TEST_ASSERT_EQUAL_UINT16(1781U, calcularPeriodoAudio(1023U, 927U));
  TEST_ASSERT_EQUAL_UINT16(1781U, calcularPeriodoAudio(1023U, 1023U));
  uint16_t anteriorLigero = calcularPeriodoAudio(0U, 927U);
  uint16_t anteriorComplejo = calcularPeriodoAudio(0U, 1023U);
  for (uint16_t adc = 1; adc <= 1023U; adc++) {
    uint16_t ligero = calcularPeriodoAudio(adc, 927U);
    uint16_t complejo = calcularPeriodoAudio(adc, 1023U);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT16(anteriorLigero, ligero);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT16(anteriorComplejo, complejo);
    anteriorLigero = ligero;
    anteriorComplejo = complejo;
  }
}

void testNotaRepetidaNecesitaTodosSusNoteOff() {
  uint8_t notas[4] = {60U, 0xFFU, 0xFFU, 0xFFU};
  uint8_t cuentas[4] = {1U, 0U, 0U, 0U};
  bool sostenidas[4] = {false, false, false, false};

  ResultadoNotaRepetida repetida =
      registrarNotaRepetida(60U, 4U, notas, cuentas, sostenidas);
  TEST_ASSERT_EQUAL_INT8(0, repetida.voz);
  TEST_ASSERT_EQUAL_UINT8(2U, cuentas[0]);

  ResultadoLiberacionVoces primera = liberarNotaEnVoces(
      60U, true, false, notas, cuentas, sostenidas, 4U, 0xFFU);
  TEST_ASSERT_EQUAL_UINT8(0U, primera.mascaraLiberada);
  TEST_ASSERT_TRUE(primera.quedanNotas);
  TEST_ASSERT_EQUAL_UINT8(1U, cuentas[0]);

  ResultadoLiberacionVoces segunda = liberarNotaEnVoces(
      60U, true, false, notas, cuentas, sostenidas, 4U, 0xFFU);
  TEST_ASSERT_EQUAL_UINT8(1U, segunda.mascaraLiberada);
  TEST_ASSERT_FALSE(segunda.quedanNotas);
}

void testSustainRetieneYPermiteReactivarUnaNota() {
  uint8_t notas[4] = {60U, 0xFFU, 0xFFU, 0xFFU};
  uint8_t cuentas[4] = {1U, 0U, 0U, 0U};
  bool sostenidas[4] = {false, false, false, false};

  ResultadoLiberacionVoces retenida = liberarNotaEnVoces(
      60U, true, true, notas, cuentas, sostenidas, 4U, 0xFFU);
  TEST_ASSERT_TRUE(retenida.quedanNotas);
  TEST_ASSERT_TRUE(sostenidas[0]);
  TEST_ASSERT_EQUAL_UINT8(0U, cuentas[0]);

  ResultadoNotaRepetida reactivada =
      registrarNotaRepetida(60U, 4U, notas, cuentas, sostenidas);
  TEST_ASSERT_EQUAL_INT8(0, reactivada.voz);
  TEST_ASSERT_TRUE(reactivada.reactivada);
  TEST_ASSERT_FALSE(sostenidas[0]);
  TEST_ASSERT_EQUAL_UINT8(1U, cuentas[0]);
}

void testAllNotesOffRespetaSustain() {
  uint8_t notas[4] = {60U, 64U, 0xFFU, 0xFFU};
  uint8_t cuentas[4] = {2U, 1U, 0U, 0U};
  bool sostenidas[4] = {false, false, false, false};

  ResultadoLiberacionVoces resultado = liberarTodasLasVoces(
      true, notas, cuentas, sostenidas, 4U, 0xFFU);
  TEST_ASSERT_TRUE(resultado.quedanNotas);
  TEST_ASSERT_EQUAL_UINT8(0U, resultado.mascaraLiberada);
  TEST_ASSERT_EQUAL_UINT8(0U, cuentas[0]);
  TEST_ASSERT_EQUAL_UINT8(0U, cuentas[1]);
  TEST_ASSERT_TRUE(sostenidas[0]);
  TEST_ASSERT_TRUE(sostenidas[1]);
}

void testVoiceStealingRotaEntreLasVocesDisponibles() {
  uint8_t cursor = 0;
  TEST_ASSERT_EQUAL_UINT8(0U, elegirVozParaRobar(cursor, 4U));
  TEST_ASSERT_EQUAL_UINT8(1U, elegirVozParaRobar(cursor, 4U));
  TEST_ASSERT_EQUAL_UINT8(2U, elegirVozParaRobar(cursor, 4U));
  TEST_ASSERT_EQUAL_UINT8(3U, elegirVozParaRobar(cursor, 4U));
  TEST_ASSERT_EQUAL_UINT8(0U, elegirVozParaRobar(cursor, 4U));
  TEST_ASSERT_EQUAL_UINT8(1U, elegirVozParaRobar(cursor, 2U));
  TEST_ASSERT_EQUAL_UINT8(0U, elegirVozParaRobar(cursor, 2U));
}

void testArpOrdenaNotasYCuentaRepeticiones() {
  uint8_t notas[4];
  uint8_t velocidades[4];
  uint8_t cuentas[4];
  bool liberadas[4];
  uint8_t cantidad;
  limpiarEstadoNotasArp(
      notas, velocidades, cuentas, liberadas, cantidad, 4U, 0xFFU);

  TEST_ASSERT_EQUAL_UINT8(
      ARP_AGREGAR_PRIMERA,
      agregarNotaAEstadoArp(
          67U, 80U, notas, velocidades, cuentas, liberadas, cantidad, 4U));
  agregarNotaAEstadoArp(
      60U, 70U, notas, velocidades, cuentas, liberadas, cantidad, 4U);
  agregarNotaAEstadoArp(
      64U, 75U, notas, velocidades, cuentas, liberadas, cantidad, 4U);
  TEST_ASSERT_EQUAL_UINT8(3U, cantidad);
  TEST_ASSERT_EQUAL_UINT8(60U, notas[0]);
  TEST_ASSERT_EQUAL_UINT8(64U, notas[1]);
  TEST_ASSERT_EQUAL_UINT8(67U, notas[2]);

  TEST_ASSERT_EQUAL_UINT8(
      ARP_AGREGAR_REPETIDA,
      agregarNotaAEstadoArp(
          64U, 100U, notas, velocidades, cuentas, liberadas, cantidad, 4U));
  TEST_ASSERT_EQUAL_UINT8(2U, cuentas[1]);
  TEST_ASSERT_EQUAL_UINT8(100U, velocidades[1]);
  TEST_ASSERT_EQUAL_UINT8(
      ARP_QUITAR_DECREMENTADA,
      quitarNotaDeEstadoArp(
          64U, false, notas, velocidades, cuentas, liberadas, cantidad, 0xFFU));
  TEST_ASSERT_EQUAL_UINT8(3U, cantidad);
  TEST_ASSERT_EQUAL_UINT8(1U, cuentas[1]);
}

void testArpSustainRetieneYLiberaSoloNotasSoltadas() {
  uint8_t notas[4];
  uint8_t velocidades[4];
  uint8_t cuentas[4];
  bool liberadas[4];
  uint8_t cantidad;
  limpiarEstadoNotasArp(
      notas, velocidades, cuentas, liberadas, cantidad, 4U, 0xFFU);
  agregarNotaAEstadoArp(
      60U, 70U, notas, velocidades, cuentas, liberadas, cantidad, 4U);
  agregarNotaAEstadoArp(
      64U, 80U, notas, velocidades, cuentas, liberadas, cantidad, 4U);

  TEST_ASSERT_EQUAL_UINT8(
      ARP_QUITAR_SOSTENIDA,
      quitarNotaDeEstadoArp(
          60U, true, notas, velocidades, cuentas, liberadas, cantidad, 0xFFU));
  TEST_ASSERT_EQUAL_UINT8(2U, cantidad);
  TEST_ASSERT_TRUE(liberadas[0]);
  TEST_ASSERT_TRUE(liberarSustainDeEstadoArp(
      notas, velocidades, cuentas, liberadas, cantidad, 0xFFU));
  TEST_ASSERT_EQUAL_UINT8(1U, cantidad);
  TEST_ASSERT_EQUAL_UINT8(64U, notas[0]);
  TEST_ASSERT_FALSE(liberadas[0]);
}

void testArpReiniciaInmediatamenteTrasStopYNotaManual() {
  TEST_ASSERT_TRUE(
      debeReiniciarArpAlAgregar(true, ARP_AGREGAR_REPETIDA));
  TEST_ASSERT_TRUE(
      debeReiniciarArpAlAgregar(true, ARP_AGREGAR_NUEVA));
  TEST_ASSERT_TRUE(
      debeReiniciarArpAlAgregar(false, ARP_AGREGAR_PRIMERA));
  TEST_ASSERT_FALSE(
      debeReiniciarArpAlAgregar(false, ARP_AGREGAR_NUEVA));
  TEST_ASSERT_FALSE(
      debeReiniciarArpAlAgregar(true, ARP_AGREGAR_SIN_ESPACIO));
}

void testArpMantieneInvariantesBajoSecuenciaLarga() {
  uint8_t notas[8];
  uint8_t velocidades[8];
  uint8_t cuentas[8];
  bool liberadas[8];
  uint8_t cantidad;
  uint8_t aleatorio = 0x5DU;
  limpiarEstadoNotasArp(
      notas, velocidades, cuentas, liberadas, cantidad, 8U, 0xFFU);

  for (uint16_t paso = 0; paso < 1000U; paso++) {
    aleatorio = aleatorio * 17U + 43U;
    uint8_t nota = 48U + (aleatorio % 20U);
    if ((aleatorio & 3U) <= 1U) {
      agregarNotaAEstadoArp(
          nota, 1U + (aleatorio & 0x7FU), notas, velocidades,
          cuentas, liberadas, cantidad, 8U);
    } else {
      quitarNotaDeEstadoArp(
          nota, (aleatorio & 4U) != 0U, notas, velocidades,
          cuentas, liberadas, cantidad, 0xFFU);
    }
    if ((paso % 31U) == 0U) {
      liberarSustainDeEstadoArp(
          notas, velocidades, cuentas, liberadas, cantidad, 0xFFU);
    }

    TEST_ASSERT_LESS_OR_EQUAL_UINT8(8U, cantidad);
    for (uint8_t i = 0; i < cantidad; i++) {
      if (i) TEST_ASSERT_GREATER_THAN_UINT8(notas[i - 1U], notas[i]);
      if (liberadas[i]) {
        TEST_ASSERT_EQUAL_UINT8(0U, cuentas[i]);
      } else {
        TEST_ASSERT_GREATER_THAN_UINT8(0U, cuentas[i]);
      }
    }
    for (uint8_t i = cantidad; i < 8U; i++) {
      TEST_ASSERT_EQUAL_UINT8(0xFFU, notas[i]);
      TEST_ASSERT_EQUAL_UINT8(0U, cuentas[i]);
      TEST_ASSERT_FALSE(liberadas[i]);
    }
  }
}

void testAdsrRecorreAttackDecaySustainYRelease() {
  ResultadoEnvolvente ataque = avanzarEnvolventeQ8(
      0U, ENV_IDLE, true, 1U, 255U, 255U, 255U, 128U, 255U);
  TEST_ASSERT_EQUAL_UINT8(ENV_DECAY, ataque.estado);
  TEST_ASSERT_EQUAL_UINT16(65535U, ataque.nivelQ8);

  ResultadoEnvolvente decay = avanzarEnvolventeQ8(
      ataque.nivelQ8, ataque.estado, true, 0U,
      255U, 255U, 255U, 128U, 255U);
  TEST_ASSERT_LESS_THAN_UINT16(ataque.nivelQ8, decay.nivelQ8);
  while (decay.estado == ENV_DECAY) {
    decay = avanzarEnvolventeQ8(
        decay.nivelQ8, decay.estado, true, 0U,
        255U, 255U, 255U, 128U, 255U);
  }
  TEST_ASSERT_EQUAL_UINT8(ENV_SUSTAIN, decay.estado);
  TEST_ASSERT_EQUAL_UINT16(32896U, decay.nivelQ8);

  ResultadoEnvolvente release = avanzarEnvolventeQ8(
      decay.nivelQ8, decay.estado, false, 0U,
      255U, 255U, 255U, 128U, 255U);
  TEST_ASSERT_EQUAL_UINT8(ENV_IDLE, release.estado);
  TEST_ASSERT_EQUAL_UINT16(0U, release.nivelQ8);
  TEST_ASSERT_TRUE(release.apagarFrecuencias);
}

void testAdsrEscalaSustainConVelocityYRetriggerDesdeCero() {
  ResultadoEnvolvente sustain = avanzarEnvolventeQ8(
      40000U, ENV_SUSTAIN, true, 0U,
      128U, 16U, 16U, 128U, 16U);
  TEST_ASSERT_EQUAL_UINT16(16448U, sustain.nivelQ8);

  ResultadoEnvolvente retrigger = avanzarEnvolventeQ8(
      sustain.nivelQ8, ENV_RELEASE, true, 2U,
      128U, 1U, 16U, 128U, 16U);
  TEST_ASSERT_EQUAL_UINT8(ENV_ATTACK, retrigger.estado);
  TEST_ASSERT_EQUAL_UINT16(16U, retrigger.nivelQ8);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(testNyquistPliegaPorOctavas);
  RUN_TEST(testIntervalosFuncionanAlDesbordarElContador);
  RUN_TEST(testNyquistNoSilenciaIncrementosValidos);
  RUN_TEST(testRatiosFmNoSilencianElModuladorEnRangoMidi);
  RUN_TEST(testOffsetDcCubreRegionesSinYConSolapamiento);
  RUN_TEST(testPitchBendTieneCentroYRangoDeDosSemitonos);
  RUN_TEST(testPeriodoAudioUsaTodoElRecorridoSeguroDelPotenciometro);
  RUN_TEST(testNotaRepetidaNecesitaTodosSusNoteOff);
  RUN_TEST(testSustainRetieneYPermiteReactivarUnaNota);
  RUN_TEST(testAllNotesOffRespetaSustain);
  RUN_TEST(testVoiceStealingRotaEntreLasVocesDisponibles);
  RUN_TEST(testArpOrdenaNotasYCuentaRepeticiones);
  RUN_TEST(testArpSustainRetieneYLiberaSoloNotasSoltadas);
  RUN_TEST(testArpReiniciaInmediatamenteTrasStopYNotaManual);
  RUN_TEST(testArpMantieneInvariantesBajoSecuenciaLarga);
  RUN_TEST(testAdsrRecorreAttackDecaySustainYRelease);
  RUN_TEST(testAdsrEscalaSustainConVelocityYRetriggerDesdeCero);
  return UNITY_END();
}

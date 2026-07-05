#ifndef SYNTH_MATH_H
#define SYNTH_MATH_H

#include <stdint.h>

static inline bool intervaloCumplido(
    uint32_t actual, uint32_t inicial, uint32_t intervalo) {
  return (actual - inicial) >= intervalo;
}

static inline uint16_t plegarIncrementoNyquist(uint32_t incremento) {
  // Conservar la clase tonal desplazando por octavas en vez de silenciar.
  while (incremento >= (1UL << 15U)) {
    incremento = (incremento + 1U) >> 1;
  }
  return incremento;
}

static inline uint8_t calcularOffsetDcOriginal(uint16_t incremento) {
  if (!incremento) return 0;
  // Sin solapamiento, cada pulso del integrador suma 1+...+28 = 406.
  if (incremento <= (65536UL / 28UL)) {
    return ((uint32_t)incremento * 406U + 32768U) >> 16;
  }
  // Con solapamiento hay intervalos de q o q+1 muestras entre reinicios.
  // Ponderarlos por el resto de la división entrega el promedio exacto.
  uint16_t periodoCorto = 65536UL / incremento;
  uint16_t resto = 65536UL - (uint32_t)periodoCorto * incremento;
  uint16_t sumaPeriodoCorto =
      ((uint16_t)periodoCorto * (57U - periodoCorto)) >> 1;
  uint32_t sumaCiclo =
      (uint32_t)incremento * sumaPeriodoCorto +
      (uint32_t)resto * (28U - periodoCorto);
  return (sumaCiclo + 32768UL) >> 16;
}

static inline uint16_t calcularFactorPitchBendQ15(int16_t bend) {
  if (bend >= 0) {
    return 32768U + ((uint32_t)bend * 4012U) / 8191U;
  }
  return 32768U - ((uint32_t)(-bend) * 3575U) / 8192U;
}

static inline uint16_t calcularPeriodoAudio(
    uint16_t adc, uint16_t periodoMinimo) {
  const uint16_t adcAfinacionNominal = 759U;
  const uint16_t periodoAfinacionNominal = 1517U;
  if (adc <= adcAfinacionNominal) {
    uint16_t recorrido = periodoAfinacionNominal - periodoMinimo;
    return periodoMinimo +
        ((uint32_t)recorrido * adc + (adcAfinacionNominal >> 1)) /
        adcAfinacionNominal;
  }
  return periodoAfinacionNominal + (adc - adcAfinacionNominal);
}

#endif

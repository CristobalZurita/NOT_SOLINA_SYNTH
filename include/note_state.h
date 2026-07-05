#ifndef NOTE_STATE_H
#define NOTE_STATE_H

#include <stdint.h>

struct ResultadoLiberacionVoces {
  uint8_t mascaraLiberada;
  bool quedanNotas;
};

struct ResultadoNotaRepetida {
  int8_t voz;
  bool reactivada;
};

static inline uint8_t elegirVozParaRobar(uint8_t& cursor, uint8_t limite) {
  if (!limite) return 0;
  uint8_t voz = cursor % limite;
  cursor = (voz + 1U) % limite;
  return voz;
}

static inline bool hayVocesActivas(const uint8_t* const notas, uint8_t cantidad,
                                   uint8_t notaLibre) {
  for (uint8_t i = 0; i < cantidad; i++) {
    if (notas[i] != notaLibre) return true;
  }
  return false;
}

static inline ResultadoNotaRepetida registrarNotaRepetida(
    uint8_t nota, uint8_t limite, const uint8_t* notas, uint8_t* cuentas,
    bool* sostenidas) {
  for (uint8_t i = 0; i < limite; i++) {
    if (notas[i] != nota) continue;
    bool reactivada = sostenidas[i];
    if (reactivada || !cuentas[i]) {
      cuentas[i] = 1;
    } else if (cuentas[i] != 0xFFU) {
      cuentas[i]++;
    }
    sostenidas[i] = false;
    return {(int8_t)i, reactivada};
  }
  return {-1, false};
}

static inline ResultadoLiberacionVoces liberarNotaEnVoces(
    uint8_t nota, bool respetarSustain, bool sustainActivo,
    uint8_t* notas, uint8_t* cuentas, bool* sostenidas, uint8_t cantidad,
    uint8_t notaLibre) {
  uint8_t mascara = 0;
  for (uint8_t i = 0; i < cantidad; i++) {
    if (notas[i] != nota) continue;
    if (cuentas[i] > 1U) {
      cuentas[i]--;
      continue;
    }
    cuentas[i] = 0;
    if (respetarSustain && sustainActivo) {
      sostenidas[i] = true;
      continue;
    }
    notas[i] = notaLibre;
    sostenidas[i] = false;
    mascara |= (uint8_t)(1U << i);
  }
  return {mascara, hayVocesActivas(notas, cantidad, notaLibre)};
}

static inline ResultadoLiberacionVoces liberarTodasLasVoces(
    bool sustainActivo, uint8_t* notas, uint8_t* cuentas, bool* sostenidas,
    uint8_t cantidad, uint8_t notaLibre) {
  uint8_t mascara = 0;
  for (uint8_t i = 0; i < cantidad; i++) {
    if (notas[i] == notaLibre) continue;
    cuentas[i] = 0;
    if (sustainActivo) {
      sostenidas[i] = true;
      continue;
    }
    notas[i] = notaLibre;
    sostenidas[i] = false;
    mascara |= (uint8_t)(1U << i);
  }
  return {mascara, hayVocesActivas(notas, cantidad, notaLibre)};
}

#endif

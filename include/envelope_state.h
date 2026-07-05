#ifndef ENVELOPE_STATE_H
#define ENVELOPE_STATE_H

#include <stdint.h>

enum EstadoEnvolvente : uint8_t {
  ENV_IDLE,
  ENV_ATTACK,
  ENV_DECAY,
  ENV_SUSTAIN,
  ENV_RELEASE
};

struct ResultadoEnvolvente {
  uint16_t nivelQ8;
  uint8_t estado;
  bool apagarFrecuencias;
};

static inline ResultadoEnvolvente avanzarEnvolventeQ8(
    uint16_t nivel, uint8_t estado, bool trig, uint8_t retrigger,
    uint8_t pico, uint8_t ataque, uint8_t decay, uint8_t sustain,
    uint8_t release) {
  if (retrigger) {
    if (retrigger >= 2U) nivel = 0;
    estado = ENV_ATTACK;
  }

  if (!trig && estado != ENV_IDLE && estado != ENV_RELEASE) {
    estado = ENV_RELEASE;
  } else if (trig && (estado == ENV_IDLE || estado == ENV_RELEASE)) {
    estado = ENV_ATTACK;
  }

  uint16_t objetivoPico = ((uint16_t)pico << 8) | pico;
  uint8_t sustainEscalado =
      ((uint16_t)sustain * pico + 255U) >> 8;
  uint16_t objetivoSustain =
      ((uint16_t)sustainEscalado << 8) | sustainEscalado;
  bool apagar = false;

  if (estado == ENV_ATTACK) {
    if (ataque == 255U) {
      nivel = objetivoPico;
      estado = ENV_DECAY;
    } else {
      uint16_t paso = (uint16_t)ataque << 4;
      if (nivel >= objetivoPico ||
          (uint16_t)(objetivoPico - nivel) <= paso) {
        nivel = objetivoPico;
        estado = ENV_DECAY;
      } else {
        nivel += paso;
      }
    }
  } else if (estado == ENV_DECAY) {
    if (nivel <= objetivoSustain) {
      nivel = objetivoSustain;
      estado = ENV_SUSTAIN;
    } else {
      uint16_t paso = (uint16_t)decay << 4;
      if ((nivel - objetivoSustain) <= paso) {
        nivel = objetivoSustain;
        estado = ENV_SUSTAIN;
      } else {
        nivel -= paso;
      }
    }
  } else if (estado == ENV_SUSTAIN) {
    nivel = objetivoSustain;
  } else if (estado == ENV_RELEASE) {
    uint16_t paso = (uint16_t)release << 4;
    if (release == 255U || nivel <= paso) {
      nivel = 0;
      estado = ENV_IDLE;
      apagar = true;
    } else {
      nivel -= paso;
    }
  } else {
    nivel = 0;
    estado = trig ? ENV_ATTACK : ENV_IDLE;
  }
  return {nivel, estado, apagar};
}

#endif

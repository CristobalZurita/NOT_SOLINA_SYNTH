#ifndef ARP_STATE_H
#define ARP_STATE_H

#include <stdint.h>

enum ResultadoAgregarNotaArp : uint8_t {
  ARP_AGREGAR_REPETIDA,
  ARP_AGREGAR_NUEVA,
  ARP_AGREGAR_PRIMERA,
  ARP_AGREGAR_SIN_ESPACIO
};

enum ResultadoQuitarNotaArp : uint8_t {
  ARP_QUITAR_NO_ENCONTRADA,
  ARP_QUITAR_DECREMENTADA,
  ARP_QUITAR_SOSTENIDA,
  ARP_QUITAR_ELIMINADA,
  ARP_QUITAR_ULTIMA
};

static inline bool debeReiniciarArpAlAgregar(
    bool estabaDetenido, ResultadoAgregarNotaArp resultado) {
  return resultado == ARP_AGREGAR_PRIMERA ||
         (estabaDetenido && resultado != ARP_AGREGAR_SIN_ESPACIO);
}

static inline void limpiarEstadoNotasArp(
    uint8_t* notas, uint8_t* velocidades, uint8_t* cuentas, bool* liberadas,
    uint8_t& cantidad, uint8_t capacidad, uint8_t notaLibre) {
  cantidad = 0;
  for (uint8_t i = 0; i < capacidad; i++) {
    notas[i] = notaLibre;
    velocidades[i] = 0;
    cuentas[i] = 0;
    liberadas[i] = false;
  }
}

static inline ResultadoAgregarNotaArp agregarNotaAEstadoArp(
    uint8_t nota, uint8_t velocidad, uint8_t* notas, uint8_t* velocidades,
    uint8_t* cuentas, bool* liberadas, uint8_t& cantidad, uint8_t capacidad) {
  for (uint8_t i = 0; i < cantidad; i++) {
    if (notas[i] != nota) continue;
    velocidades[i] = velocidad;
    if (cuentas[i] != 0xFFU) cuentas[i]++;
    liberadas[i] = false;
    return ARP_AGREGAR_REPETIDA;
  }
  if (cantidad >= capacidad) return ARP_AGREGAR_SIN_ESPACIO;

  uint8_t posicion = cantidad;
  while (posicion && notas[posicion - 1U] > nota) {
    notas[posicion] = notas[posicion - 1U];
    velocidades[posicion] = velocidades[posicion - 1U];
    cuentas[posicion] = cuentas[posicion - 1U];
    liberadas[posicion] = liberadas[posicion - 1U];
    posicion--;
  }
  notas[posicion] = nota;
  velocidades[posicion] = velocidad;
  cuentas[posicion] = 1;
  liberadas[posicion] = false;
  bool primera = cantidad == 0U;
  cantidad++;
  return primera ? ARP_AGREGAR_PRIMERA : ARP_AGREGAR_NUEVA;
}

static inline void eliminarNotaDeEstadoArp(
    uint8_t posicion, uint8_t* notas, uint8_t* velocidades, uint8_t* cuentas,
    bool* liberadas, uint8_t& cantidad, uint8_t notaLibre) {
  for (uint8_t i = posicion; (i + 1U) < cantidad; i++) {
    notas[i] = notas[i + 1U];
    velocidades[i] = velocidades[i + 1U];
    cuentas[i] = cuentas[i + 1U];
    liberadas[i] = liberadas[i + 1U];
  }
  cantidad--;
  notas[cantidad] = notaLibre;
  velocidades[cantidad] = 0;
  cuentas[cantidad] = 0;
  liberadas[cantidad] = false;
}

static inline ResultadoQuitarNotaArp quitarNotaDeEstadoArp(
    uint8_t nota, bool sustainActivo, uint8_t* notas, uint8_t* velocidades,
    uint8_t* cuentas, bool* liberadas, uint8_t& cantidad, uint8_t notaLibre) {
  uint8_t posicion = cantidad;
  for (uint8_t i = 0; i < cantidad; i++) {
    if (notas[i] == nota) {
      posicion = i;
      break;
    }
  }
  if (posicion == cantidad) return ARP_QUITAR_NO_ENCONTRADA;
  if (cuentas[posicion] > 1U) {
    cuentas[posicion]--;
    return ARP_QUITAR_DECREMENTADA;
  }
  if (sustainActivo) {
    cuentas[posicion] = 0;
    liberadas[posicion] = true;
    return ARP_QUITAR_SOSTENIDA;
  }
  eliminarNotaDeEstadoArp(
      posicion, notas, velocidades, cuentas, liberadas, cantidad, notaLibre);
  return cantidad ? ARP_QUITAR_ELIMINADA : ARP_QUITAR_ULTIMA;
}

static inline bool liberarSustainDeEstadoArp(
    uint8_t* notas, uint8_t* velocidades, uint8_t* cuentas, bool* liberadas,
    uint8_t& cantidad, uint8_t notaLibre) {
  bool cambio = false;
  uint8_t i = 0;
  while (i < cantidad) {
    if (!liberadas[i]) {
      i++;
      continue;
    }
    eliminarNotaDeEstadoArp(
        i, notas, velocidades, cuentas, liberadas, cantidad, notaLibre);
    cambio = true;
  }
  return cambio;
}

static inline void sostenerTodasLasNotasArp(
    uint8_t* cuentas, bool* liberadas, uint8_t cantidad) {
  for (uint8_t i = 0; i < cantidad; i++) {
    cuentas[i] = 0;
    liberadas[i] = true;
  }
}

#endif

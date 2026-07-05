#!/usr/bin/env python3
"""Measure worst configured Timer1 ISR paths with the AVR simulator."""

from __future__ import annotations

import argparse
import glob
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path


VECTOR_ENTRY_CYCLES = 7  # Hardware entry (4) plus ATmega328P vector JMP (3).
TIMER1_VECTOR = "__vector_11"


def find_tool(name: str) -> Path:
  direct = shutil.which(name)
  if direct:
    return Path(direct)
  roots = [
      os.environ.get("PLATFORMIO_CORE_DIR"),
      str(Path.home() / ".platformio"),
      "/tmp/solina-pio-core",
  ]
  for root in filter(None, roots):
    candidate = Path(root) / "packages" / "toolchain-atmelavr" / "bin" / name
    if candidate.exists():
      return candidate
    windows_candidate = candidate.with_suffix(".exe")
    if windows_candidate.exists():
      return windows_candidate
  raise SystemExit(f"No se encontró {name}; ejecutar primero `pio run -e uno`.")


def gdb_environment(gdb: Path, temporary: Path) -> dict[str, str]:
  environment = os.environ.copy()
  if not shutil.which("ldd"):
    return environment
  ldd = subprocess.run(
      ["ldd", str(gdb)], text=True, capture_output=True, check=False).stdout
  links = {}
  if "libncurses.so.5 => not found" in ldd:
    links["libncurses.so.5"] = "libncurses.so.6"
  if "libtinfo.so.5 => not found" in ldd:
    links["libtinfo.so.5"] = "libtinfo.so.6"
  if not links:
    return environment

  library_dir = temporary / "gdb-libs"
  library_dir.mkdir()
  for old_name, new_name in links.items():
    matches = (
        glob.glob(f"/usr/lib/*-linux-gnu/{new_name}") +
        glob.glob(f"/lib/*-linux-gnu/{new_name}"))
    if not matches:
      raise SystemExit(f"{gdb} requiere {old_name} y no se encontró {new_name}.")
    (library_dir / old_name).symlink_to(matches[0])
  previous = environment.get("LD_LIBRARY_PATH")
  environment["LD_LIBRARY_PATH"] = (
      str(library_dir) if not previous else f"{library_dir}:{previous}")
  return environment


def read_symbols(nm: Path, elf: Path) -> dict[str, tuple[int, int]]:
  output = subprocess.run(
      [str(nm), "-n", "-S", "-C", str(elf)],
      text=True, capture_output=True, check=True).stdout
  symbols = {}
  pattern = re.compile(
      r"^([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+\w\s+(.+)$")
  for line in output.splitlines():
    match = pattern.match(line)
    if match:
      symbols[match.group(3)] = (
          int(match.group(1), 16), int(match.group(2), 16))
  return symbols


def read_numeric_macro(source: Path, name: str) -> int:
  match = re.search(
      rf"^#define\s+{re.escape(name)}\s+(\d+)(?:U|UL)?\s*$",
      source.read_text(), re.MULTILINE)
  if not match:
    raise SystemExit(f"No se encontró el valor numérico de {name}.")
  return int(match.group(1))


def disassemble_vector(
    objdump: Path, elf: Path, start: int, size: int
) -> tuple[dict[int, str], int, str]:
  output = subprocess.run(
      [
          str(objdump), "-d", "-C",
          f"--start-address={start}", f"--stop-address={start + size}", str(elf),
      ],
      text=True, capture_output=True, check=True).stdout
  instructions = {}
  pattern = re.compile(
      r"\s*([0-9a-f]+):\s+(?:[0-9a-f]{2}\s+)+"
      r"\s*([a-z][a-z0-9.]*)\b")
  for line in output.splitlines():
    match = pattern.match(line)
    if match:
      instructions[int(match.group(1), 16)] = match.group(2)
  return_addresses = [
      address for address, opcode in instructions.items() if opcode == "reti"]
  if not return_addresses:
    raise SystemExit("No se encontró RETI en Timer1.")
  return instructions, min(return_addresses), output


def instruction_cycles(path: list[int], instructions: dict[int, str]) -> int:
  cycles = 0
  two_cycle = {
      "push", "pop", "ld", "ldd", "st", "std", "lds", "sts", "adiw",
      "sbiw", "mul", "muls", "mulsu", "fmul", "fmuls", "fmulsu", "rjmp",
      "ijmp", "sbi", "cbi",
  }
  three_cycle = {"lpm", "elpm", "rcall", "jmp", "icall"}
  four_cycle = {"call", "ret", "reti"}
  skip = {"cpse", "sbrc", "sbrs", "sbic", "sbis"}
  for index, address in enumerate(path):
    opcode = instructions.get(address)
    if opcode is None:
      raise SystemExit(f"Instrucción desconocida en 0x{address:04x}.")
    following = path[index + 1] if index + 1 < len(path) else None
    if opcode in two_cycle:
      cost = 2
    elif opcode in three_cycle:
      cost = 3
    elif opcode in four_cycle:
      cost = 4
    elif opcode.startswith("br"):
      cost = 2 if following is not None and following != address + 2 else 1
    elif opcode in skip:
      if following is None or following == address + 2:
        cost = 1
      elif following == address + 4:
        cost = 2
      else:
        cost = 3
    else:
      cost = 1
    cycles += cost
  return cycles


def set_memory(symbols: dict[str, tuple[int, int]], name: str,
               value: int, width: int = 1, offset: int = 0) -> str:
  address = symbols[name][0] + offset
  kind = "unsigned char" if width == 1 else "unsigned short"
  return f"set {{{kind}}}0x{address:x} = {value}"


def measure_path(
    gdb: Path,
    environment: dict[str, str],
    elf: Path,
    symbols: dict[str, tuple[int, int]],
    instructions: dict[int, str],
    start: int,
    return_address: int,
    mode: int,
    fm_algorithm: int,
    temporary: Path,
) -> tuple[int, int]:
  trace = temporary / f"trace-{mode}.txt"
  commands = [
      "set pagination off",
      "set confirm off",
      f"set logging file {trace}",
      "set logging overwrite on",
      "set logging on",
      "target sim",
      "load",
      "break main",
      "run",
      set_memory(symbols, "samplePeriod", 758, 2),
      set_memory(symbols, "lfoPitchOffset", 0),
      set_memory(symbols, "FLANGER_MIX", 255),
      set_memory(symbols, "RING_MIX", 255),
      set_memory(symbols, "ringIncrement", 1000, 2),
      set_memory(symbols, "FUZZ_DRIVE", 255),
      set_memory(symbols, "FUZZ_MIX", 255),
      set_memory(symbols, "fuzzType", 2),
      set_memory(symbols, "volume", 255),
      set_memory(symbols, "FM_INDEX", 255),
      set_memory(symbols, "fmFeedback", 127),
      set_memory(symbols, "fmAlgorithm", fm_algorithm),
      set_memory(symbols, "dcoWaveformType", mode),
  ]
  frequencies = (1000, 1500, 1100, 1600, 1200, 1700, 1300, 1800)
  for index, frequency in enumerate(frequencies):
    commands.append(set_memory(symbols, "FREQ", frequency, 2, index * 2))
    commands.append(set_memory(symbols, "DCOPH", 65000, 2, index * 2))
    commands.append(set_memory(symbols, "integrators", 28, 1, index))
    commands.append(set_memory(
        symbols, "dcoTables", symbols["sinetable"][0], 2, index * 2))
  commands += [
      f"set $pc = 0x{start:x}",
      "set $instructions = 0",
      f"while $pc != 0x{return_address:x}",
      "  stepi",
      "  set $instructions = $instructions + 1",
      "end",
      'printf "INSTRUCTIONS=%u\\n", $instructions',
      "set logging off",
  ]
  command_file = temporary / f"measure-{mode}.gdb"
  command_file.write_text("\n".join(commands) + "\n")
  subprocess.run(
      [str(gdb), "--batch", "-q", str(elf), "-x", str(command_file)],
      text=True, capture_output=True, env=environment, check=True)

  addresses = []
  for line in trace.read_text().splitlines():
    match = re.match(r"0x([0-9a-f]+) ", line)
    if match:
      addresses.append(int(match.group(1), 16))
  path = [start] + addresses
  if not path or path[-1] != return_address:
    raise SystemExit(f"La traza del modo {mode} no alcanzó RETI.")
  return len(path), instruction_cycles(path, instructions) + VECTOR_ENTRY_CYCLES


def main() -> int:
  parser = argparse.ArgumentParser()
  parser.add_argument("--elf", type=Path, default=Path(".pio/build/uno/firmware.elf"))
  parser.add_argument("--source", type=Path, default=Path("src/MIERCOLES_1203.ino"))
  parser.add_argument("--margin", type=int, default=128)
  args = parser.parse_args()

  gdb = find_tool("avr-gdb")
  nm = find_tool("avr-nm")
  objdump = find_tool("avr-objdump")
  symbols = read_symbols(nm, args.elf)
  start, size = symbols[TIMER1_VECTOR]
  instructions, return_address, _ = disassemble_vector(
      objdump, args.elf, start, size)
  light_budget = read_numeric_macro(
      args.source, "AUDIO_OCR_MIN_ORIGINAL_FM") + 1
  complex_budget = read_numeric_macro(
      args.source, "AUDIO_OCR_MIN_TABLAS_SH") + 1
  configurations = (
      ("original", 0, 2, light_budget),
      ("tabla", 4, 2, complex_budget),
      ("sample-hold", 6, 2, complex_budget),
      ("fm-ring", 7, 2, light_budget),
  )

  failed = False
  with tempfile.TemporaryDirectory(prefix="solina-isr-") as directory:
    temporary = Path(directory)
    environment = gdb_environment(gdb, temporary)
    for name, mode, algorithm, budget in configurations:
      count, cycles = measure_path(
          gdb, environment, args.elf, symbols, instructions, start,
          return_address, mode, algorithm, temporary)
      headroom = budget - cycles
      status = "OK" if headroom >= args.margin else "FALLO"
      print(
          f"{name:12} {cycles:4} ciclos, presupuesto {budget:4}, "
          f"margen {headroom:3} ({count} instrucciones): {status}")
      failed |= headroom < args.margin
  return 1 if failed else 0


if __name__ == "__main__":
  raise SystemExit(main())

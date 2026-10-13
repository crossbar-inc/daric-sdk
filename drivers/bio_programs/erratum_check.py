#!/usr/bin/env python3
"""
erratum_check.py  -  Scan an assembled BIO program for the two known
BIO silicon errata (see libs/bio-lib/README.md in xous-core):

  BUG1 "phantom rs1": on LUI/AUIPC/JAL, an rs1 field (bits[19:15]) equal
       to 16..19 triggers a spurious FIFO pop even though those opcodes
       have no rs1 operand.
  BUG2 "phantom rs2": on any instruction that is not R/S/B-type, an rs2
       field (bits[24:20]) equal to 20 triggers a spurious quantum wait.
       (This is also why compressed instructions are forbidden.)

Usage:
    python3 erratum_check.py bio_i2c.bin
Exit code 1 if any instruction trips an erratum pattern.
"""

import struct
import sys

# Major opcodes (bits[6:0])
LUI = 0x37
AUIPC = 0x17
JAL = 0x6F
R_TYPE = {0x33}          # OP
S_TYPE = {0x23}          # STORE
B_TYPE = {0x63}          # BRANCH


def check(words):
    errors = []
    for i, w in enumerate(words):
        opcode = w & 0x7F
        rs1 = (w >> 15) & 0x1F
        rs2 = (w >> 20) & 0x1F

        if opcode in (LUI, AUIPC, JAL) and 16 <= rs1 <= 19:
            errors.append((i, w, f"BUG1 phantom rs1={rs1} (spurious FIFO pop)"))

        if opcode not in R_TYPE | S_TYPE | B_TYPE and rs2 == 20:
            errors.append((i, w, "BUG2 phantom rs2=20 (spurious quantum wait)"))

        if (w & 0x3) != 0x3:
            errors.append((i, w, "compressed instruction (forbidden on BIO)"))
    return errors


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(2)

    with open(sys.argv[1], "rb") as f:
        data = f.read()
    if len(data) % 4:
        data += b"\x00" * (4 - len(data) % 4)
    words = struct.unpack(f"<{len(data)//4}I", data)

    errors = check(words)
    if errors:
        for idx, w, msg in errors:
            print(f"  word {idx} (offset 0x{idx*4:03x}): 0x{w:08X}  {msg}")
        print(f"ERRATUM CHECK FAILED: {len(errors)} hit(s) in {sys.argv[1]}")
        sys.exit(1)
    print(f"erratum check OK: {len(words)} instructions in {sys.argv[1]}")


if __name__ == "__main__":
    main()

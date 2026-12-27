#!/usr/bin/env python3
"""Writes chip_steps.inc: what the second model (chip_model.py) does with each of the 65,536 words, from eight states made by chance: one number for every 64 words, which test_steps.cpp computes from the processor.

    python chip_steps.py > chip_steps.inc
    python chip_steps.py 3010 5          one step in words: the word 3010 from its state 5

A state is made from the word and its number alone, by the rules below and in test_steps.cpp: registers, status register, program counter, and a memory in which every word is a number computed from its address. The two
stack pointers are even, and so are the vectors; of the other registers and of the program's own words many are not, so there are address errors of every kind.
"""
import sys

from chip_model import SUPERVISOR, WHOLE, Chip

STATES = 8


def mix(z):
    z = (z ^ z >> 16) * 0x85EBCA6B & WHOLE
    z = (z ^ z >> 13) * 0xC2B2AE35 & WHOLE
    return z ^ z >> 16


class Chance:
    def __init__(self, state):
        self.state = state

    def next(self):
        self.state = self.state + 0x9E3779B9 & WHOLE
        return mix(self.state)


def value(chance):
    """Any number, or in some cases one that is short, small, none, or close to 0 from below."""
    number, sort = chance.next(), chance.next() & 7
    return (number & 0xFF, number & 0x1F, 0, number | 0xFFFFFF00)[sort] if sort < 4 else number


def prepare(word, state):
    chance = Chance(word << 8 | state)
    key = chance.next()

    def behind(address):
        number = mix((address ^ key) * 0x9E3779B1 & WHOLE) & 0xFFFF
        return number & ~1 if address < 0x400 and address & 2 else number

    chip = Chip(behind)
    chip.d = [value(chance) for _ in range(8)]
    for i in range(7):
        number = value(chance)
        chip.a[i] = number & ~1 if chance.next() & 3 else number
    chip.a[7], chip.other, chip.pc = (chance.next() & ~1 for _ in range(3))
    chip.sr = chance.next() & 0xA71F
    if chance.next() & 1:
        chip.sr |= SUPERVISOR
    chip.memory[chip.pc & 0xFFFFFF] = word
    return chip


def result(chip):
    yield from chip.d
    yield from chip.a
    supervisor = chip.sr & SUPERVISOR
    yield from (chip.pc, chip.sr, chip.other if supervisor else chip.a[7], chip.a[7] if supervisor else chip.other, chip.clocks, int(chip.stopped))
    for kind, address, size, number in chip.log:
        yield (kind == "w") << 31 | size << 24 | address
        yield number


def number_of(word, state):
    chip = prepare(word, state)
    chip.run_one()
    number = 0x811C9DC5
    for item in result(chip):
        number = (number ^ item) * 0x01000193 & WHOLE
        number ^= number >> 15
    return number


def number_of_word(word):
    number = 0
    for state in range(STATES):
        number = mix(number ^ number_of(word, state))
    return number


def tell(word, state):
    def line(chip):
        print("  d", *("%08X" % r for r in chip.d))
        print("  a", *("%08X" % r for r in chip.a), "  the other stack pointer %08X" % chip.other)
        print("  pc %08X  sr %04X" % (chip.pc, chip.sr))

    chip = prepare(word, state)
    print("%04X, state %d" % (word, state))
    line(chip)
    chip.run_one()
    line(chip)
    print("  %d clocks%s, the number %08X, for all states of the word %08X" % (chip.clocks, ", stopped" if chip.stopped else "", number_of(word, state), number_of_word(word)))
    for kind, address, size, number in chip.log:
        print("  %s%d %06X %0*X" % (kind, 8 * size, address, 2 * size, number))


def main():
    if len(sys.argv) == 3:
        return tell(int(sys.argv[1], 16), int(sys.argv[2]))
    print("// Written by chip_steps.py: one number for every 64 words, from 0000 on.")
    row = []
    for first in range(0, 0x10000, 64):
        number = 0
        for word in range(first, first + 64):
            number = mix(number ^ number_of_word(word))
        row.append("0x%08X," % number)
        if len(row) == 16:
            print(" ".join(row))
            row = []


if __name__ == "__main__":
    main()

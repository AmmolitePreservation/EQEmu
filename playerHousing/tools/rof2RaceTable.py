"""Writes content/rof2RaceTable.tsv: the race tags RoF2's eqgame.exe registers, by race and gender (0 male, 1 female, 2 neither).

The client fills its race table in one constructor (0x50a5f0), which calls the register routine (0x50a440) once for each of its
859 entries with the race, the gender and the three-character tag a spawn of that race and gender is drawn with. The input is
Ghidra's decompile of that constructor, where every call shows its arguments as constants; a tag given by address is read from
the executable. A call this cannot read stops the run.

Usage: python rof2RaceTable.py <decompile of 0x50a5f0> <eqgame.exe>
"""
import os, re, struct, sys

here = os.path.dirname(os.path.abspath(__file__))
tablePath = os.path.join(here, '..', 'content', 'rof2RaceTable.tsv')
callPattern = re.compile(r'FUN_0050a440\((0x[0-9a-f]+|\d+),(0x[0-9a-f]+|\d+),(?:"([^"]*)"|&DAT_([0-9a-f]+)),(?:0x[0-9a-f]+|\d+),(?:0x[0-9a-f]+|\d+)\);')


def sectionRanges(image):
  header = struct.unpack_from('<I', image, 0x3c)[0]
  sections = struct.unpack_from('<H', image, header + 6)[0]
  optionalSize = struct.unpack_from('<H', image, header + 20)[0]
  imageBase = struct.unpack_from('<I', image, header + 24 + 28)[0]
  table = header + 24 + optionalSize
  return imageBase, [struct.unpack_from('<IIII', image, table + index * 40 + 8) for index in range(sections)]


def textAt(image, imageBase, ranges, address):
  for virtualSize, virtualAddress, rawSize, rawPointer in ranges:
    start = imageBase + virtualAddress
    if start <= address < start + max(virtualSize, rawSize):
      offset = rawPointer + address - start
      return image[offset:image.index(b'\0', offset)].decode('ascii')
  raise ValueError(f'address {address:#x} is in no section of the executable')


def registrations(decompile, image):
  imageBase, ranges = sectionRanges(image)
  rows = []
  for line in decompile.splitlines():
    if 'FUN_0050a440(' not in line or line.lstrip().startswith(('void', 'function')):
      continue
    match = callPattern.search(line)
    if not match:
      raise ValueError(f'a register call this cannot read: {line.strip()}')
    race, gender, literal, address = match.groups()
    rows.append((int(race, 0), int(gender, 0), literal if literal is not None else textAt(image, imageBase, ranges, int(address, 16))))
  if len(rows) != len(set((race, gender) for race, gender, _ in rows)):
    raise ValueError('a race and gender is registered twice')
  return sorted(rows)


def readTable():
  """(race, gender) -> tag, from content/rof2RaceTable.tsv."""
  with open(tablePath, encoding='utf-8') as file:
    lines = file.read().splitlines()
  if lines[0] != 'race\tgender\ttag':
    raise ValueError(f'{tablePath}: unexpected header {lines[0]!r}')
  return {(int(race), int(gender)): tag for race, gender, tag in (line.split('\t') for line in lines[1:])}


def main():
  with open(sys.argv[1], encoding='utf-8') as file:
    decompile = file.read()
  with open(sys.argv[2], 'rb') as file:
    image = file.read()
  rows = registrations(decompile, image)
  with open(tablePath, 'w', newline='\n', encoding='utf-8') as file:
    file.write('race\tgender\ttag\n' + ''.join(f'{race}\t{gender}\t{tag}\n' for race, gender, tag in rows))
  print(f'wrote {tablePath}: {len(rows)} entries, {len({race for race, _, _ in rows})} races')


if __name__ == '__main__':
  main()

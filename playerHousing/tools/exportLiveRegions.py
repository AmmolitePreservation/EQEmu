"""Writes content/liveRegions.tsv: the areas of Sunrise Hills' 75 plots as Live's client holds them.

A region object of 96 bytes in a neighborhood capture carries, from +0x0c, the matrix that maps the unit box to the region: two rows
of half extents in the client's y, x order, the half height, and the center as y, x, z. A box is written as EQEmu's x and y, full
sizes across and along its heading, and the heading, which of its two opposite values is the plot's border stone's
(content/sunriseHillsPlots.json). Every capture that has the regions must agree; the ones before MQ2PeridotLive read them have none.

Usage: python exportLiveRegions.py --live <livedumps clone>
"""
import argparse, csv, glob, json, math, os, struct

here = os.path.dirname(os.path.abspath(__file__))
content = os.path.join(here, '..', 'content')
matrixAt, regionSize = 0x0c, 96
agreeUnits = 0.01


def regionsOf(path):
  regions, regionId = {}, None
  for line in open(path, encoding='latin-1'):
    fields = line.rstrip('\r\n').split('\t')
    if fields[0] == 'region' and len(fields) == 4 and fields[3].isdigit():
      regionId = int(fields[3])
    elif fields[0] == 'raw' and regionId is not None:
      if int(fields[1]) != regionSize:
        raise ValueError(f'{path}: region {regionId} has {fields[1]} bytes, not {regionSize}')
      regions[regionId] = struct.unpack_from('<16f', bytes.fromhex(fields[2]), matrixAt)
      regionId = None
  return regions


def box(matrix, stoneHeading):
  acrossY, acrossX, alongY, alongX = matrix[0], matrix[1], matrix[4], matrix[5]
  if any(abs(matrix[i]) > agreeUnits for i in (2, 3, 6, 7, 8, 9, 11)) or matrix[15] != 1 or abs(acrossY * alongY + acrossX * alongX) > 1:
    raise ValueError(f'not an upright box: {matrix}')
  heading = math.degrees(math.atan2(alongX, alongY)) / 360 * 512
  # The box is the same turned half around; a square one also a quarter.
  turns = 128 if abs(math.hypot(acrossY, acrossX) - math.hypot(alongY, alongX)) < agreeUnits else 256
  heading = min((heading + turns * i for i in range(-4, 8)), key=lambda turned: abs(turned - stoneHeading))
  if abs(heading - stoneHeading) > 2:
    raise ValueError(f'the box is turned {heading:.1f}, its stone {stoneHeading}')
  return (matrix[13], matrix[12], matrix[14], 2 * math.hypot(acrossY, acrossX), 2 * math.hypot(alongY, alongX), 2 * matrix[10], heading % 512)


def main():
  parser = argparse.ArgumentParser(description='Write content/liveRegions.tsv.')
  parser.add_argument('--live', required=True, help='a livedumps clone')
  live = parser.parse_args().live
  agreed, captures = {}, 0
  for path in sorted(glob.glob(os.path.join(live, 'captures', 'peridotLiveZone_neighborhood_*.txt'))):
    regions = regionsOf(path)
    captures += bool(regions)
    for regionId, matrix in regions.items():
      if max(abs(a - b) for a, b in zip(agreed.setdefault(regionId, matrix), matrix)) > agreeUnits:
        raise ValueError(f'{path}: region {regionId} differs from an earlier capture')
  definitions = {int(row['areaId']): row for row in csv.DictReader(open(os.path.join(live, 'master', 'definitions.tsv'), encoding='latin-1'), delimiter='\t')
                 if int(row['areaId'])}
  plots = {plot['address']: plot for plot in json.load(open(os.path.join(content, 'sunriseHillsPlots.json')))}
  if set(agreed) != set(definitions):
    raise ValueError(f"Live's regions {sorted(agreed)} are not its plots' areas {sorted(definitions)}")
  with open(os.path.join(content, 'liveRegions.tsv'), 'w', encoding='ascii', newline='\n') as out:
    out.write('areaId\taddress\tx\ty\tz\tsizeX\tsizeY\tsizeZ\theading\n')
    for regionId in sorted(agreed):
      address = definitions[regionId]['address']
      out.write('\t'.join([str(regionId), address] + [f'{value:.3f}' for value in box(agreed[regionId], plots[address]['heading'])]) + '\n')
  print(f'wrote content/liveRegions.tsv: {len(agreed)} regions, the same in {captures} captures')


if __name__ == '__main__':
  main()

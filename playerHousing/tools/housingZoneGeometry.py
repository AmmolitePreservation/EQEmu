"""Derives the entry point (a safe point) of each interior Live never sold from the RoF2 client's zone files, and checks that its
front door (makeHousingDoorsSql.py) stands in the doorway there.

EQG version 1-3 zones: the terrain mesh (.ter, in the zone's .eqg) is used in its own coordinates, and the .zon's object
placements are in the same frame (their first stored angle is the turn about the vertical, as azone reads it); EQEmu's
coordinates are that frame's (y, x, z) (azone and EQEmu's map loader both swap x and y), so /loc, which prints y first,
reads the file's coordinates directly. Checked on Live: both Palatial Guild Hall readings stand 2.95 above a floor.

Floors are the upward-facing surfaces (the raw frame mirrors nothing, so floors face up and ceilings down). The entry is
the first point at least 10 units inside the front door, walking toward the main floor's centre (the level with the most
floor), over a floor no more than 5 below the door's bottom; 2.95 above the lowest such floor. The door object of the zone's
own .zon is no guide: some zones keep it out of sight below or behind the house, only to load the model.

Usage: python3 housingZoneGeometry.py <folder with the zones' .eqg and .zon files> [zone ...]   (no zone: the zones whose entry
points makeHousingZonesSql.py holds, each checked against it)
"""
import math, os, struct, sys
import numpy as np
from eqgV4Placements import readPFS

playerAboveFloor = 2.95
stepInside = 10.0
doorwayUnits, doorwayGapUnits = 0.1, 0.35


def readZon(path):
  buf = open(path, 'rb').read()
  magic, version, pool, modelCount, objectCount, regionCount, lightCount = struct.unpack_from('<4s6I', buf, 0)
  if magic != b'EQGZ':
    raise ValueError(f'{path}: not an EQGZ zone file')
  strings = buf[28:28 + pool]
  text = lambda offset: strings[offset:strings.index(b'\0', offset)].decode('latin-1')
  position = 28 + pool
  models = [text(struct.unpack_from('<I', buf, position + 4 * i)[0]) for i in range(modelCount)]
  position += 4 * modelCount
  objects = []
  for _ in range(objectCount):
    modelIndex, nameOffset, x, y, z, turn, tilt, roll, scale = struct.unpack_from('<iI7f', buf, position)
    position += 36
    if version > 1:
      position += 4 + 4 * struct.unpack_from('<I', buf, position)[0]
    objects.append(dict(model=models[modelIndex], name=text(nameOffset), position=(x, y, z), turn=turn, scale=scale))
  return objects


def readTer(buf):
  magic, version, pool, materialCount, vertexCount, triangleCount = struct.unpack_from('<4s5I', buf, 0)
  if magic != b'EQGT':
    raise ValueError('not an EQGT terrain mesh')
  position = 24 + pool
  for _ in range(materialCount):
    position += 16 + 12 * struct.unpack_from('<4I', buf, position)[3]
  for vertexSize in (44, 40, 36, 32):
    trianglesAt = position + vertexCount * vertexSize
    if trianglesAt + triangleCount * 20 > len(buf):
      continue
    records = np.frombuffer(buf, dtype=np.uint8, count=triangleCount * 20, offset=trianglesAt).reshape(triangleCount, 20)
    indices = records[:, :12].copy().view('<u4').reshape(triangleCount, 3)
    if (indices < vertexCount).all():
      vertices = np.frombuffer(buf, dtype=np.uint8, count=vertexCount * vertexSize, offset=position).reshape(vertexCount, vertexSize)
      return vertices[:, :12].copy().view('<f4').reshape(vertexCount, 3).astype(float), indices
  raise ValueError('no vertex layout gives valid triangle indices')


def floorSurfaces(vertices, indices):
  a, b, c = vertices[indices[:, 0]], vertices[indices[:, 1]], vertices[indices[:, 2]]
  normal = np.cross(b - a, c - a)
  area = np.linalg.norm(normal, axis=1) / 2
  upward = normal[:, 2] > 0.7 * np.maximum(2 * area, 1e-9)
  return a[upward], b[upward], c[upward], area[upward]


def surfaceHeightsAt(a, b, c, x, y):
  v0, v1, v2 = c[:, :2] - a[:, :2], b[:, :2] - a[:, :2], np.array([x, y]) - a[:, :2]
  d00, d01, d11 = (v0 * v0).sum(1), (v0 * v1).sum(1), (v1 * v1).sum(1)
  d20, d21 = (v2 * v0).sum(1), (v2 * v1).sum(1)
  denominator = d00 * d11 - d01 * d01
  valid = np.abs(denominator) > 1e-9
  u = np.where(valid, (d11 * d20 - d01 * d21) / np.where(valid, denominator, 1), -1)
  v = np.where(valid, (d00 * d21 - d01 * d20) / np.where(valid, denominator, 1), -1)
  inside = (u >= 0) & (v >= 0) & (u + v <= 1)
  return a[inside, 2] + u[inside] * (c[inside, 2] - a[inside, 2]) + v[inside] * (b[inside, 2] - a[inside, 2])


def modelBounds(buf):
  magic, version, pool, materialCount, vertexCount = struct.unpack_from('<4s4I', buf, 0)
  if magic != b'EQGM':
    raise ValueError('not an EQGM model')
  position = 28 + pool
  for _ in range(materialCount):
    position += 16 + 12 * struct.unpack_from('<4I', buf, position)[3]
  size = 44 if version >= 3 else 32
  vertices = np.frombuffer(buf, dtype=np.uint8, count=vertexCount * size, offset=position).reshape(vertexCount, size)[:, :12].copy().view('<f4')
  return vertices.min(0), vertices.max(0)


def crossings(vertices, indices, point, axis):
  """Where the line through the point along an axis crosses the mesh, in order."""
  across = [i for i in range(3) if i != axis]
  a, b, c = (vertices[indices[:, corner]] for corner in range(3))
  v0, v1, v2 = (c - a)[:, across], (b - a)[:, across], np.array([point[i] for i in across]) - a[:, across]
  d00, d01, d11 = (v0 * v0).sum(1), (v0 * v1).sum(1), (v1 * v1).sum(1)
  d20, d21 = (v2 * v0).sum(1), (v2 * v1).sum(1)
  denominator = d00 * d11 - d01 * d01
  flat = np.abs(denominator) <= 1e-9
  denominator = np.where(flat, 1, denominator)
  u, v = (d11 * d20 - d01 * d21) / denominator, (d00 * d21 - d01 * d20) / denominator
  inside = ~flat & (u >= 0) & (v >= 0) & (u + v <= 1)
  return np.sort(a[inside, axis] + u[inside] * (c - a)[inside, axis] + v[inside] * (b - a)[inside, axis])


def around(values, at):
  if not (values < at).any() or not (values > at).any():
    raise ValueError(f'no surface on both sides of {at:.2f}')
  return float(values[values < at].max()), float(values[values > at].min())


def terrainOf(zoneDirectory, zoneName):
  terrains = [o for o in readZon(os.path.join(zoneDirectory, f'{zoneName}.zon')) if o['model'].lower().endswith('.ter')]
  if len(terrains) != 1:
    raise ValueError(f'{zoneName}: {len(terrains)} terrain placements')
  archive = {name.lower(): data for name, data in readPFS(os.path.join(zoneDirectory, f'{zoneName}.eqg')).items()}
  return (*readTer(archive[terrains[0]['model'].lower()]), archive)


def checkFrontDoor(zoneDirectory, zoneName, door):
  """The door must fill the doorway it stands in: its middle on the doorway's, its bottom on the floor, the opening no wider than it."""
  model, x, y, z, size = door
  vertices, indices, archive = terrainOf(zoneDirectory, zoneName)
  low, high = (bound * size / 100 for bound in modelBounds(archive[f'{model.lower()}.mod']))
  middle = (y, x, z + (low[2] + high[2]) / 2)
  left, right = around(crossings(vertices, indices, middle, 1), middle[1])
  floor, ceiling = around(crossings(vertices, indices, middle, 2), middle[2])
  problems = []
  if abs((left + right) / 2 - x) > doorwayUnits:
    problems.append(f'the doorway\'s middle is {(left + right) / 2:.2f}, the door\'s {x}')
  if abs(z + low[2] - floor) > doorwayUnits:
    problems.append(f'the floor is at {floor:.2f}, the door\'s bottom at {z + low[2]:.2f}')
  if right - left > high[0] - low[0] or ceiling - floor > high[2] - low[2] + doorwayGapUnits:
    problems.append(f'the opening of {right - left:.2f} by {ceiling - floor:.2f} is larger than the door of {high[0] - low[0]:.2f} by {high[2] - low[2]:.2f}')
  if problems:
    raise ValueError(f'{zoneName}: ' + '; '.join(problems))


def entryPoint(zoneDirectory, zoneName, door):
  model, doorX, doorY, doorZ, size = door
  vertices, indices, archive = terrainOf(zoneDirectory, zoneName)
  a, b, c, area = floorSurfaces(vertices, indices)
  centres = (a + b + c) / 3
  heights = np.round(centres[:, 2] / 2) * 2
  levels, inverse = np.unique(heights, return_inverse=True)
  mainLevel = levels[np.argmax(np.bincount(inverse, weights=area))]
  onMain = np.abs(centres[:, 2] - mainLevel) <= 2
  mainCentre = (centres[onMain, :2] * area[onMain, None]).sum(0) / area[onMain].sum()
  doorway = np.array([doorY, doorX])
  lowest = doorZ + modelBounds(archive[f'{model.lower()}.mod'])[0][2] * size / 100 - 5
  distance = np.linalg.norm(mainCentre - doorway)
  for step in np.arange(stepInside, distance + 1.0, 1.0):
    x, y = doorway + (mainCentre - doorway) / distance * step
    heightsHere = surfaceHeightsAt(a, b, c, x, y)
    usable = heightsHere[heightsHere >= lowest]
    if len(usable):
      floor = usable.min()
      break
  else:
    raise ValueError(f'{zoneName}: no floor between the front door and the main floor centre')
  return dict(zone=zoneName, fileX=float(x), fileY=float(y), floor=float(floor),
              safeX=round(float(y), 1), safeY=round(float(x), 1), safeZ=round(float(floor) + playerAboveFloor, 1))


def show(point):
  print(f"{point['zone']:20} EQEmu safe point ({point['safeX']:7.1f}, {point['safeY']:7.1f}, {point['safeZ']:6.1f})  "
        f"/loc ({point['fileX']:7.1f}, {point['fileY']:7.1f})")


if __name__ == '__main__':
  sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
  from makeHousingDoorsSql import derivedFrontDoors
  from makeHousingZonesSql import housingZones
  directory, names = sys.argv[1], sys.argv[2:]
  if names:
    for zoneName in names:
      show(entryPoint(directory, zoneName, derivedFrontDoors[zoneName]))
  else:
    for zoneId, version, zoneName, title, liveHeader, held in housingZones:
      if held is None:
        continue
      checkFrontDoor(directory, zoneName, derivedFrontDoors[zoneName])
      point = entryPoint(directory, zoneName, derivedFrontDoors[zoneName])
      show(point)
      derived = (point['safeX'], point['safeY'], point['safeZ'])
      if derived != tuple(held[:3]):
        raise ValueError(f'{zoneName}: the zone files give {derived}, makeHousingZonesSql.py holds {tuple(held[:3])}')
    print("every derived entry point is the one makeHousingZonesSql.py holds, and every derived front door fills its doorway")

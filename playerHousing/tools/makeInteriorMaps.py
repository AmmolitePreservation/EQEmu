"""Writes serverMaps/: the collision map (.map), navigation mesh (.nav) and water map (.wtr) of the eight house interiors that EQEmu's maps
package lacks, from the RoF2 client's zone files. Without them a pet in one of these houses cannot find its way around a wall. The files
are zonewright's (server/serverMapFiles.py and server/serverNav.py: azone's map, and map_edit's mesh with its default settings), so this
runs with zonewright's Python after its syncTooling. The interiors hold no water, so each .wtr is empty.

Usage: <zonewright>/.venv/Scripts/python makeInteriorMaps.py --zonewright <clone> --client <RoF2 client folder>
"""
import argparse, os, pathlib, sys

here = pathlib.Path(__file__).resolve().parent
zones = ['phinterior1a1', 'phinterior1a2', 'phinterior1a3', 'phinterior1b1', 'phinterior1d1', 'phinterior3a1', 'phinterior3a2', 'phinterior3a3']


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--zonewright', required=True, type=pathlib.Path)
  parser.add_argument('--client', required=True, type=pathlib.Path)
  arguments = parser.parse_args()
  sys.path.insert(0, str(arguments.zonewright / 'server'))
  import eqgFiles
  import serverMapFiles
  import serverNav
  toolingRoot = pathlib.Path(os.environ['LOCALAPPDATA']) / 'zonewright'
  for zone in zones:
    loose = arguments.client / f'{zone}.zon'
    files = serverMapFiles.zoneFilesOf((arguments.client / f'{zone}.eqg').read_bytes(), loose.read_bytes() if loose.exists() else None)
    if eqgFiles.parseZone(files['zon'], f'{zone}.zon')['regions']:
      raise ValueError(f'{zone}.zon holds regions; an empty .wtr would drop them')
    collision = serverMapFiles.mapBytes(files)
    water = serverMapFiles.waterBytes([])
    mesh, _ = serverNav.navBytes(collision, water, toolingRoot, lambda *progress: None)
    for folder, extension, data in (('base', 'map', collision), ('nav', 'nav', mesh), ('water', 'wtr', water)):
      target = here.parent / 'serverMaps' / folder / f'{zone}.{extension}'
      target.parent.mkdir(parents=True, exist_ok=True)
      target.write_bytes(data)
    print(f'{zone}: {len(collision)}, {len(mesh)} and {len(water)} bytes')


main()

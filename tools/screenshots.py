#!/usr/bin/env python3
# LLM maintained
# Takes the screenshots in docs/images again, with the args in docs/spec/screenshots.md. Only for macOS: the program can
# only write pictures with Metal, and 'sips' converts them.
#
#   tools/screenshots.py [-p program] [-o directory] [name...]
#
# Without names, it takes all of them, for instance: tools/screenshots.py -o /tmp/new page-river page-castle
import argparse
import concurrent.futures
import pathlib
import re
import shlex
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIST = ROOT / 'docs/spec/screenshots.md'
PROGRAM = ROOT / '.fibs/dist/macos-ninja-release/miriquidi.app/Contents/MacOS/miriquidi'
ROW = re.compile(r'^\| `([\w-]+)\.jpg` \| `([^`]+)` \| (?:(\d+)x(\d+)\+(\d+)\+(\d+))? ?\|$')
QUALITY = '80'          # of the JPEG


def read_list():
    shots = {}
    for line in LIST.read_text(encoding='utf-8').splitlines():
        if row := ROW.match(line):
            name, args, *crop = row.groups()
            shots[name] = (shlex.split(args), crop if crop[0] else None)
    return shots


def take(program, out, name, args, crop):
    with tempfile.TemporaryDirectory() as tmp:
        tga = f'{tmp}/{name}.tga'
        # more frames than the default, so that all clouds and trees are there
        common = ['attract=0', 'hud=off', 'quality=2', 'frames=90', f'shot={tga}']
        subprocess.run([program, *common, *args], check=True, capture_output=True, timeout=120)
        convert = ['sips', '-s', 'format', 'jpeg', '-s', 'formatOptions', QUALITY]
        if crop:
            w, h, x, y = crop
            convert += ['-c', h, w, '--cropOffset', y, x]
        subprocess.run([*convert, tga, '--out', f'{out}/{name}.jpg'], check=True, capture_output=True)
    return name


def main():
    parser = argparse.ArgumentParser(description='Takes the screenshots in docs/spec/screenshots.md again.')
    parser.add_argument('-p', '--program', default=str(PROGRAM))
    parser.add_argument('-o', '--out', default=str(ROOT / 'docs/images'))
    parser.add_argument('names', nargs='*')
    opts = parser.parse_args()
    shots = read_list()
    names = opts.names or list(shots)
    if unknown := [n for n in names if n not in shots]:
        parser.error(f'not in {LIST.name}: {", ".join(unknown)}')
    pathlib.Path(opts.out).mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for job in [pool.submit(take, opts.program, opts.out, n, *shots[n]) for n in names]:
            print(job.result(), flush=True)


if __name__ == '__main__':
    main()

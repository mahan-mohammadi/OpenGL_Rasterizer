#!/usr/bin/env python3
"""Capture native 1080p frames from the actual renderer, without resizing."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SCENES = {
    'reflection': ['--planar', '--probes', '--probe-size', '256'],
    'materials': ['--ssao'],
    'optics': ['--bloom-pyramid'],
    'temple': ['--pcss', '--bloom-pyramid'],
    'neon': ['--bloom-pyramid'],
    'cavern': ['--bloom-pyramid'],
}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--renderer', type=Path, default=ROOT/'build-ui/renderer')
    parser.add_argument('--scene', choices=SCENES, action='append')
    args = parser.parse_args()
    exe = args.renderer.resolve()
    if not exe.is_file():
        parser.error(f'Renderer not found: {exe}')
    output = ROOT/'showcase/screenshots'
    output.mkdir(parents=True, exist_ok=True)
    for scene in args.scene or SCENES:
        with tempfile.TemporaryDirectory(dir=output) as tmp:
            path = Path(tmp)/'capture.png'
            subprocess.run([str(exe), '--scene', scene, '--width', '1920', '--height', '1080', '--fixed-camera', '--quality', 'high', '--fxaa', '--frames', '60', '--stats', *SCENES[scene], '--screenshot', str(path)], cwd=ROOT, check=True)
            with path.open('rb') as f:
                header = f.read(24)
            if len(header) != 24 or header[:8] != b'\x89PNG\r\n\x1a\n' or header[12:16] != b'IHDR':
                raise SystemExit(f'{scene}: invalid PNG')
            size = struct.unpack('>II', header[16:24])
            if size != (1920, 1080):
                raise SystemExit(f'{scene}: actual framebuffer {size}; use a 1920x1080 or larger display, or Xvfb. No resizing performed.')
            dest = output/f'm108_{scene}_1080p.png'
            path.replace(dest)
            print(f'Native 1080p capture: {dest}', flush=True)

if __name__ == '__main__':
    main()

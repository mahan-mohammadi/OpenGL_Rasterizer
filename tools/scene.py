#!/usr/bin/env python3
"""Launch reproducible external scenes; no shell expansion or extra dependencies."""
import argparse
import json
import math
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'assets/external/khronos'
REPO = 'https://github.com/KhronosGroup/glTF-Sample-Assets.git'
MODELS = ('Sponza', 'CarConcept', 'AntiqueCamera', 'ToyCar')
FLAGS = {'ssao', 'fxaa', 'pcss', 'profile-gpu', 'stats', 'bloom-pyramid', 'no-skybox', 'auto-probe', 'fixed-camera', 'ssr-hiz', 'ssr-temporal', 'ui'}


def fetch(models=MODELS):
    ASSETS.parent.mkdir(parents=True, exist_ok=True)
    if not ASSETS.exists():
        subprocess.run(['git', 'clone', '--depth', '1', '--filter=blob:none', '--sparse', REPO, str(ASSETS)], check=True)
    subprocess.run(['git', '-C', str(ASSETS), 'sparse-checkout', 'add', *('Models/' + x for x in models)], check=True)
    subprocess.run(['git', '-C', str(ASSETS), 'rev-parse', 'HEAD'], check=True)


def command(config, executable, require_files=True):
    allowed = {'model', 'environment', 'quality', 'eye', 'target', 'sun_intensity', 'ibl_intensity', 'exposure', 'flags'}
    if not isinstance(config, dict) or set(config) - allowed:
        raise ValueError('Unknown scene configuration keys')
    def path(value):
        if not isinstance(value, str) or not value:
            raise ValueError('Expected nonempty asset path')
        p = ROOT / value
        if require_files and not p.is_file():
            raise ValueError(f'Asset missing: {p}')
        return str(p)
    args = [str(executable), path(config['model'])]
    if 'environment' in config:
        args += ['--env', path(config['environment'])]
    quality = config.get('quality', 'medium')
    if quality not in ('low', 'medium', 'high', 'ultra'):
        raise ValueError('Invalid quality')
    args += ['--quality', quality]
    def number(x):
        if isinstance(x, bool) or not isinstance(x, (int, float)) or not math.isfinite(x):
            raise ValueError('Expected finite number')
        return str(x)
    for key in ('eye', 'target'):
        if key in config:
            v = config[key]
            if not isinstance(v, list) or len(v) != 3:
                raise ValueError(f'{key} needs three coordinates')
            args += ['--camera-' + key, *(number(x) for x in v)]
    if config.get('eye') is not None and config.get('eye') == config.get('target'):
        raise ValueError('Camera eye and target coincide')
    for key in ('sun_intensity', 'ibl_intensity', 'exposure'):
        if key in config:
            n = number(config[key])
            if float(n) < 0 or (key == 'exposure' and float(n) == 0):
                raise ValueError(f'Invalid {key}')
            args += ['--' + key.replace('_', '-'), n]
    flags = config.get('flags', [])
    if not isinstance(flags, list) or any(not isinstance(f, str) or f not in FLAGS for f in flags):
        raise ValueError('Unknown scene flag')
    return args + ['--' + f for f in flags]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='action', required=True)
    fetch_parser = sub.add_parser('fetch')
    fetch_parser.add_argument('models', nargs='*', metavar='MODEL')
    run = sub.add_parser('run')
    run.add_argument('config', type=Path)
    run.add_argument('--renderer', type=Path, default=ROOT / 'build/renderer')
    run.add_argument('--ui', action='store_true')
    run.add_argument('--dry-run', action='store_true')
    opts = parser.parse_args()
    if opts.action == 'fetch':
        if any(model not in MODELS for model in opts.models):
            parser.error("Unknown model; choose from " + ", ".join(MODELS))
        fetch(opts.models or MODELS)
    else:
        config = json.loads(opts.config.read_text())
        args = command(config, opts.renderer.resolve(), not opts.dry_run)
        if opts.ui and '--ui' not in args:
            args.append('--ui')
        if opts.dry_run:
            print(json.dumps(args, indent=2))
        else:
            return subprocess.run(args, cwd=ROOT).returncode
    return 0

if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))

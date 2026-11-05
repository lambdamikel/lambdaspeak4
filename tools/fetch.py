#!/usr/bin/env python3
"""The loader's favourites, fetched from GitHub the first time they are used.

The ROMs, discs and drum kits the loader offers by name live in Mike's other
public repositories -- LambdaSpeak3 and the vector head -- not in this one,
which carries no third-party binaries (LICENSE-NOTE.md). A checkout of those
repositories beside this one is still used first. Without one, a favourite is
downloaded from the repository that already publishes it, at a fixed commit,
checked against the SHA-256 recorded here, and kept in a cache:

    ~/.cache/lambdaspeak4/<repository>/<path in it>     ($XDG_CACHE_HOME honoured)

So nothing is fetched until it is picked, nothing unverified is ever used,
and a file can never silently change under the loader: a new version means a
new manifest.

    python3 tools/fetch.py              what is local, cached, or still remote
    python3 tools/fetch.py --get        fetch everything now (e.g. before going offline)
    python3 tools/fetch.py --update     rebuild fetch.json from the sibling checkouts

`--update` refuses a file that is modified or untracked in its checkout, and
a commit that is not on GitHub yet, because the manifest has to name bytes
anybody can download.
"""
import hashlib, json, os, sys, tempfile, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
MANIFEST = os.path.join(HERE, 'fetch.json')
CACHE = os.path.join(os.environ.get('XDG_CACHE_HOME') or os.path.expanduser('~/.cache'),
                     'lambdaspeak4')
PREFIX = 'fetch:'          # how a not-yet-downloaded favourite travels as a path

#  The repositories, by the directory name a sibling checkout has.
REPOS = {
    'LambdaSpeak3': 'lambdamikel/LambdaSpeak3',
    'animated-speaking-cpc-vector-head': 'lambdamikel/animated-speaking-cpc-vector-head',
}


class FetchError(OSError):
    pass


def _norm(rel):
    """A favourite's key: its path relative to this checkout, as the loader
    spells it -- '../LambdaSpeak3/cpc/tfm/LS3.ROM'."""
    return os.path.normpath(rel).replace(os.sep, '/')


_manifest = None


def manifest():
    global _manifest
    if _manifest is None:
        try:
            with open(MANIFEST) as f:
                _manifest = json.load(f)
        except (OSError, ValueError):
            _manifest = {'repos': {}, 'files': {}}
    return _manifest


def entry(rel):
    """The manifest's record for a favourite file, or None."""
    return manifest()['files'].get(_norm(rel))


def known(rel):
    return entry(rel) is not None


def known_dir(rel):
    d = _norm(rel) + '/'
    return any(k.startswith(d) for k in manifest()['files'])


def _sibling(rel):
    return os.path.normpath(os.path.join(ROOT, rel))


def _cache_path(e):
    return os.path.join(CACHE, e['repo'], *e['path'].split('/'))


def _sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 16), b''):
            h.update(chunk)
    return h.hexdigest()


_verified = set()


def cached(rel):
    """The cached copy of a favourite, if it is there and still right."""
    e = entry(rel)
    if not e:
        return None
    p = _cache_path(e)
    if p in _verified:
        return p
    if os.path.isfile(p) and os.path.getsize(p) == e['size'] and _sha(p) == e['sha256']:
        _verified.add(p)
        return p
    return None


def path(rel):
    """Where a favourite is without downloading anything: the sibling
    checkout first, then the cache. None if it would have to be fetched."""
    p = _sibling(rel)
    if os.path.isfile(p):
        return p
    return cached(rel)


def url(e):
    repo = manifest()['repos'][e['repo']]
    return 'https://raw.githubusercontent.com/%s/%s/%s' % (
        repo['github'], repo['commit'], urllib.parse.quote(e['path']))


def get(rel, say=None):
    """A favourite's local path, downloading it first if need be."""
    p = path(rel)
    if p:
        return p
    e = entry(rel)
    if not e:
        raise FetchError(f'{rel}: not here, and not a file this tool knows how to fetch')
    if say:
        say(f'downloading {os.path.basename(e["path"])} from github.com/'
            f'{manifest()["repos"][e["repo"]]["github"]} …')
    try:
        with urllib.request.urlopen(url(e), timeout=30) as r:
            data = r.read(e['size'] + 1)
    except OSError as x:
        raise FetchError(f'{os.path.basename(e["path"])}: download failed -- {x}')
    if len(data) != e['size'] or hashlib.sha256(data).hexdigest() != e['sha256']:
        raise FetchError(f'{os.path.basename(e["path"])}: the download is not the '
                         f'file the manifest names -- not using it')
    dest = _cache_path(e)
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(dest))
    with os.fdopen(fd, 'wb') as f:
        f.write(data)
    os.replace(tmp, dest)
    _verified.add(dest)
    return dest


def dir_path(rel):
    """A favourite folder, without downloading: the sibling checkout's, or
    the cache's once every file the manifest lists for it is there."""
    p = _sibling(rel)
    if os.path.isdir(p):
        return p
    d = _norm(rel) + '/'
    files = [k for k in manifest()['files'] if k.startswith(d)]
    if files and all(cached(k) for k in files):
        return os.path.dirname(cached(files[0]))
    return None


def get_dir(rel, say=None):
    """A favourite folder's local path, downloading what is missing."""
    p = dir_path(rel)
    if p:
        return p
    d = _norm(rel) + '/'
    files = [k for k in manifest()['files'] if k.startswith(d)]
    if not files:
        raise FetchError(f'{rel}: not here, and not a folder this tool knows how to fetch')
    for k in files:
        get(k, say)
    return os.path.dirname(cached(files[0]))


def is_remote(p):
    return isinstance(p, str) and p.startswith(PREFIX)


def resolve(p, say=None):
    """A path as the loader passes it around: a `fetch:` one is downloaded."""
    return get(p[len(PREFIX):], say) if is_remote(p) else p


#  ---- building the manifest -------------------------------------------------

def _git(repo_dir, *args):
    import subprocess
    return subprocess.run(['git', '-C', repo_dir] + list(args), check=True,
                          capture_output=True, text=True).stdout


def update():
    """Rebuild fetch.json from the sibling checkouts, for every favourite the
    loader names."""
    import romloader                # the lists live with the tabs that use them
    import dskloader
    rels = []
    for _, _, cands in romloader.BUILTINS:
        rels += [c for c in cands if c.startswith('../')]
    rels += [r for _, r in romloader.DISC_BUILTINS if r.startswith('../')]
    for _, d, _ in romloader.KIT_BUILTINS:
        full = _sibling(d)
        if os.path.isdir(full):
            rels += [_norm(os.path.join(d, f)) for f in sorted(os.listdir(full))
                     if os.path.isfile(os.path.join(full, f))]

    out = {'repos': {}, 'files': {}}
    for rel in rels:
        rel = _norm(rel)
        name = rel.split('/')[1]
        if name not in REPOS:
            continue
        full = _sibling(rel)
        if not os.path.isfile(full):
            print(f'  skip   {rel}: not in the sibling checkout')
            continue
        repo_dir = _sibling('../' + name)
        inner = os.path.relpath(full, repo_dir).replace(os.sep, '/')
        if not _git(repo_dir, 'ls-files', inner).strip():
            sys.exit(f'{rel}: not tracked in {name} -- commit and push it first')
        if _git(repo_dir, 'status', '--porcelain', '--', inner).strip():
            sys.exit(f'{rel}: modified in {name} -- commit and push it first')
        if name not in out['repos']:
            head = _git(repo_dir, 'rev-parse', 'HEAD').strip()
            if not _git(repo_dir, 'branch', '-r', '--contains', head).strip():
                sys.exit(f'{name}: {head[:8]} is not on GitHub yet -- push it first')
            out['repos'][name] = {'github': REPOS[name], 'commit': head}
        data = open(full, 'rb').read()
        e = {'repo': name, 'path': inner, 'size': len(data),
             'sha256': hashlib.sha256(data).hexdigest()}
        #  What the loader needs to know about a file before it has it: a ROM's
        #  fingerprint, to recognise it in a slot; a disc's length and sum, to
        #  recognise it in a flash disc slot.
        if rel.lower().endswith('.rom') and len(data) >= 6:
            e['fingerprint'] = list(romloader.fingerprint(data))
        if rel.lower().endswith('.dsk'):
            e['dsk_sum'] = dskloader.sum32(data)
        out['files'][rel] = e
        print(f'  ok     {rel}')
    with open(MANIFEST, 'w') as f:
        json.dump(out, f, indent=1, sort_keys=True)
        f.write('\n')
    print(f'{len(out["files"])} files from {len(out["repos"])} repositories -> {MANIFEST}')


def main(argv):
    if '--update' in argv:
        return update()
    m = manifest()
    for rel in sorted(m['files']):
        where = ('local ' if os.path.isfile(_sibling(rel)) else
                 'cached' if cached(rel) else 'remote')
        if '--get' in argv and where == 'remote':
            get(rel, print)
            where = 'cached'
        print(f'  {where}  {rel}')


if __name__ == '__main__':
    main(sys.argv[1:])

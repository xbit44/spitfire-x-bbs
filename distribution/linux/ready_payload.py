
def ready_payload(base, manifest):
    """Stage a new board that also accepts ordinary installer upgrades."""
    import hashlib, json
    payload = base / 'payload'
    for folder in (payload, *payload.rglob('*')):
        if folder.is_dir():
            rel = folder.relative_to(payload).parts
            folder.chmod(0o755 if rel and rel[0] == 'docs' else 0o700)
    stock, programs = {}, {}
    for row in manifest['files']:
        name = row['path']
        if name.startswith('docs/'):
            stock[name] = row['sha256']
        if row['policy']=='always' and name.split('/')[0] in ('bin','web'):
            programs[name] = row['sha256']
        mode = 0o700 if int(row['mode'], 8) & 0o111 else (0o644 if name.startswith('docs/') else 0o600)
        (payload / name).chmod(mode)
    receipt = dict(format=1, layout_schema=manifest['layout_schema'], version=manifest['version'],
                   platform=manifest['platform'], stock_docs=stock, program_files=programs,
                   package_sha256=hashlib.sha256((base/'package-manifest.json').read_bytes()).hexdigest())
    if 'package_revision' in manifest:
        receipt['package_revision']=manifest['package_revision']
    marker=payload/'.sfx-installed.json'
    with marker.open('x', encoding='utf-8') as stream:
        marker.chmod(0o600)
        json.dump(receipt, stream, indent=2)
        stream.write('\n')

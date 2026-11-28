#!/usr/bin/env python3
"""Verify saved scientific bytes, including decompressed native captures.
This checks artifact integrity; it does not turn failed requirements into passes.
"""
from pathlib import Path
import gzip,hashlib,json
repo=Path(__file__).resolve().parents[2]
manifest=repo/'docs/metrics/lab4-20261125/manifest.json'
data=json.loads(manifest.read_text())
verified=0
for record in data['files']:
    path=repo/record['destination']
    assert path.is_relative_to(repo),'Path outside evidence root'
    h=hashlib.sha256(path.read_bytes()).hexdigest()
    assert h==record['saved_sha256'],str(path.relative_to(repo))
    if 'decompressed_sha256' in record:
        decoded=hashlib.sha256()
        with gzip.open(path,'rb') as stream:
            while block:=stream.read(1024*1024):decoded.update(block)
        assert decoded.hexdigest()==record['decompressed_sha256'],str(path.relative_to(repo))
    elif not record.get('portable_path_mapping_only'):
        assert h==record['source_sha256'],str(path.relative_to(repo))
    verified+=1
print(f'Verified {verified} artifact identities; inspect per-run results for functional status.')

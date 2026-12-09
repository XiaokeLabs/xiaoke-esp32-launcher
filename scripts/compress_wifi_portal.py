#!/usr/bin/env python3
"""Deterministically embed the upstream UI without changing its rendered bytes."""
from pathlib import Path
import argparse,gzip,hashlib,json
ROOT=Path(__file__).resolve().parents[1]
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--check',action='store_true');args=p.parse_args()
 folder=ROOT/'main/network/wifi_portal';source=json.loads((folder/'SOURCE.json').read_text())
 for name,meta in source['files'].items():
  raw=(folder/name).read_bytes();packed=gzip.compress(raw,compresslevel=9,mtime=0)
  if hashlib.sha256(raw).hexdigest()!=meta['sha256']:raise ValueError('Review and update the source record for '+name)
  path=folder/(name+'.gz')
  if args.check:
   if not path.is_file() or path.read_bytes()!=packed:raise ValueError('Stale compressed portal: '+name)
  else:path.write_bytes(packed)
if __name__=='__main__':main()

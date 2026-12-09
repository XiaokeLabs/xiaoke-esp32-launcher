#!/usr/bin/env python3
"""Verify exact-board update/recovery artifacts without flashing hardware."""
import argparse,hashlib,json,struct,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'contracts'))
from artifact import validate_image,validate_partition_table

def sha(data):return hashlib.sha256(data).hexdigest()
def verify(names):
 profiles={v['name']:v for v in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']}
 results=[]
 for name in names:
  profile=profiles[name];flash=profile['flash_mb'];directory=ROOT/'dist'/name/f'{flash}mb'
  meta=json.loads((directory/'base.json').read_text());data=(directory/'base.bin').read_bytes()
  recovery=json.loads((directory/'factory/recovery.json').read_text());full=(directory/'factory/full.bin').read_bytes()
  app=meta['install']['app'];raw=data[app['source_offset']:app['source_offset']+app['image_size']]
  assert meta['supported_boards']==recovery['supported_boards']==[name],name
  assert meta['target']==profile['target'],name
  assert len(data)==meta['size'] and sha(data)==meta['sha256'],name
  assert sha(raw)==app['sha256'],name
  assert len(full)==recovery['size']==flash*0x100000 and sha(full)==recovery['sha256'],name
  assert raw==full[0x20000:0x20000+len(raw)],name
  csv=(directory/'partitions.csv').read_bytes()
  assert sha(csv)==recovery['layout_id'],name
  validate_partition_table(full[0x8000:0x9000],csv.decode())
  row=next(line.split(',') for line in csv.decode().splitlines() if line.startswith('factory,'))
  assert int(row[3],0)==0x20000,name
  factory_size=int(row[4],0)
  _,sdk=validate_image(raw,meta['target'],factory_size)
  assert sdk.startswith('v6.1'),name
  end=24
  for _ in range(raw[1]):end+=8+struct.unpack_from('<I',raw,end+4)[0]
  end=(end+16)&~15
  assert raw[23]==1 and hashlib.sha256(raw[:end]).digest()==raw[end:end+32],name
  results.append(dict(variant=name,target=meta['target'],sdk=sdk,raw_size=len(raw),raw_sha256=sha(raw),base_size=len(data),base_sha256=sha(data),factory_size=factory_size,pool_start=0x20000+factory_size,recovery_size=len(full),recovery_sha256=sha(full),hardware_verified=False))
 return results

def main():
 parser=argparse.ArgumentParser();parser.add_argument('variants',nargs='+');parser.add_argument('--output',type=Path,required=True);args=parser.parse_args()
 result={'sdk_commit':json.loads((ROOT/'contracts/sdk-lock.json').read_text())['commit'],'checks':['exact identity','raw/merged SHA256','ESP appended digest','full flash size','factory image match'],'base_packages':verify(args.variants),'hardware_verified':False,'live_cloud_verified':False}
 source_files=[]
 # Bind the evidence to all Base source/manifests and vendored native drivers,
 # including shared board headers and the IDF 6.1 HUB75 patch. Generated build
 # target locks are not source inputs; the SDK Git commit is recorded above.
 for base in ['main','contracts','components','optional_components']:
  for p in (ROOT/base).rglob('*'):
   if p.is_file() and (p.suffix in {'.c','.cc','.cpp','.h','.hpp','.json','.cmake','.yml','.yaml','.defaults','.py'} or p.name in {'CMakeLists.txt','Kconfig'} or p.name.startswith('Kconfig.')):
    source_files.append(p)
 source_files += [ROOT/'CMakeLists.txt',ROOT/'sdkconfig.defaults']
 result['source_sha256']={str(p.relative_to(ROOT)):sha(p.read_bytes()) for p in sorted(set(source_files))}
 args.output.write_text(json.dumps(result,indent=2)+'\n');print('Verified',len(result['base_packages']),'Base packages')
if __name__=='__main__':main()

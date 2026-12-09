#!/usr/bin/env python3
"""Audit actual App packages against Core; build candidates are not support claims.

No Hub, network, device I/O or flashing. A failed package aborts the gate rather
than silently dropping a previously declared variant from the support report.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
from install_geometry_host import write_header
sys.path.insert(0,str(ROOT/'contracts'))
from app_contract import load_base_profile, check_image_identity, check_image_digest, check_port, check_config, check_image_revision
from artifact import validate_image, validate_partition_table


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verify_package(app_root,path,require_core_update=False,core_builds=None):
    meta=json.loads(path.read_text())
    boards=meta['supported_boards']
    if len(boards)!=1:raise ValueError('Each physical build must declare exactly one board')
    profile=load_base_profile(app_root,boards[0])
    if meta['target']!=profile['target'] or meta['min_flash_size']!=profile['flash_mb']*0x100000:
        raise ValueError('Package target/Flash differs from Core')
    binary=path.parent/(meta['id']+'.bin')
    data=binary.read_bytes()
    if len(data)!=meta['size'] or sha(data)!=meta['sha256']:raise ValueError('Merged image checksum/size mismatch')
    install=meta['install']['app']
    offset,size=install['source_offset'],install['image_size']
    raw=data[offset:offset+size]
    if len(raw)!=size or sha(raw)!=install['sha256']:raise ValueError('App Range checksum mismatch')
    version,sdk=validate_image(raw,profile['target'],install['partition_size'])
    if version!=meta['version']:raise ValueError('Version label differs from firmware')
    identity=check_image_identity(raw,profile,meta['id'])
    revision=check_image_revision(raw,profile)
    if identity!=meta['build_identity']:raise ValueError('Compiled/package identity mismatch')
    check_image_digest(raw)
    csv=(path.parent/'partitions.csv').read_bytes()
    if sha(csv)!=meta['layout_id']:raise ValueError('Source partition layout digest mismatch')
    validate_partition_table(data[0x8000:0x9000],csv.decode())
    resources=[]
    for resource in meta['install']['partitions']:
        offset,size=resource['source_offset'],resource['copy_size']
        payload=data[offset:offset+size]
        if len(payload)!=size or sha(payload)!=resource['sha256']:raise ValueError('Resource Range checksum mismatch')
        if meta['id']=='xiaozhi':
            if resource['label']!='assets' or len(payload)<12:raise ValueError('Missing Xiaozhi assets')
            files,checksum,length=struct.unpack_from('<III',payload)
            if not files or not 0<length<=len(payload)-12 or sum(payload[12:12+length])&0xffff!=checksum:
                raise ValueError('Native Xiaozhi asset header/checksum mismatch')
        resources.append({'label':resource['label'],'size':size,'sha256':sha(payload)})
    core_dir=(core_builds or {}).get(profile['name'],ROOT/'dist'/profile['name']/f"{profile['flash_mb']}mb")
    core_build=ROOT/'build/idf-6.1'/core_dir.relative_to(ROOT/'dist')
    evidence=json.loads((core_build/'base-build.json').read_text())
    for key,value in {'variant':profile['name'],'target':profile['target'],
        'flash_mb':profile['flash_mb'],'psram':profile['psram'],
        'sdk_commit':json.loads((ROOT/'contracts/sdk-lock.json').read_text())['commit'],
        'configured':True,'firmware_built':True}.items():
        if evidence.get(key)!=value:raise ValueError('Core build evidence differs: '+key)
    check_config(core_build/'sdkconfig',profile)
    base=json.loads((core_dir/'base.json').read_text())
    base_data=(core_dir/'base.bin').read_bytes()
    if base['supported_boards']!=boards or base['target']!=profile['target'] or sha(base_data)!=base['sha256']:
        raise ValueError('No matching validated Core artifact')
    base_install=base['install']['app']
    core_raw=base_data[base_install['source_offset']:base_install['source_offset']+base_install['image_size']]
    if sha(core_raw)!=base_install['sha256']:raise ValueError('Core App Range mismatch')
    core_csv=(core_dir/'partitions.csv').read_bytes()
    recovery=json.loads((core_dir/'factory/recovery.json').read_text())
    if sha(core_csv)!=recovery['layout_id']:raise ValueError('Core recovery geometry digest mismatch')
    factory=next(line.split(',') for line in core_csv.decode().splitlines() if line.startswith('factory,'))
    factory_size=int(factory[4],0)
    if int(factory[3],0)!=0x20000 or not 0x100000<=factory_size<=0x200000 or factory_size&0xffff:
        raise ValueError('Invalid Core protected factory')
    if evidence.get('source_envelope_version',1)<2:
        source_factory=next(line.split(',') for line in csv.decode().splitlines() if line.startswith('factory,'))
        if int(source_factory[3],0)!=0x20000 or int(source_factory[4],0)!=factory_size:
            raise ValueError('Source factory envelope requires a newer Core installer')
    core_version,core_sdk=validate_image(core_raw,profile['target'],factory_size)
    if sdk!=core_sdk:raise ValueError('App/Core compiled SDK versions differ')
    check_image_digest(core_raw)
    check_image_revision(core_raw,profile)
    app_alignment=evidence.get('app_size_alignment',0x10000)
    if app_alignment not in (0x1000,0x10000) or recovery.get('app_size_alignment',0x10000)!=app_alignment:
        raise ValueError('Core allocation alignment evidence mismatch')
    if require_core_update:
        budget=json.loads((ROOT/'catalog/factory-budgets.json').read_text())['variants'][profile['name']]
        reserve=0 if profile['flash_mb']==4 else 128*1024
        if (evidence.get('core_update_version')!=1 or recovery.get('core_update_version')!=1 or
                evidence.get('factory_budget')!=budget or budget['factory_size']!=factory_size or
                recovery.get('factory_size')!=factory_size or
                evidence.get('factory_growth_reserve')!=reserve or
                len(core_raw)+reserve>factory_size):
            raise ValueError('Core update generation or frozen factory growth budget differs')
    profile={**profile,'factory_size':factory_size,'app_size_alignment':app_alignment}
    return meta,profile,{'board':boards[0],'target':profile['target'],'flash_mb':profile['flash_mb'],
        'psram':profile['psram'],'chip_revision':revision,'sdk':sdk,'app_version':version,'metadata_sha256':sha(path.read_bytes()),
        'merged_sha256':sha(data),'raw_sha256':sha(raw),'raw_size':len(raw),'resources':resources,
        'core_merged_sha256':base['sha256'],
        'core_sdkconfig_sha256':sha((core_build/'sdkconfig').read_bytes()),
        'core_build_evidence_sha256':sha((core_build/'base-build.json').read_bytes()),
        'core_factory_size':factory_size,'core_pool_start':0x20000+factory_size,
        'core_app_size_alignment':app_alignment,
        'core_version':core_version,'core_update_version':evidence.get('core_update_version',0),
        'core_factory_growth_reserve':evidence.get('factory_growth_reserve',0),
        'hardware_verified':False}


def compile_gate(directory):
    write_header(directory)
    cxx=os.environ.get('CXX') or shutil.which('c++')
    cc=os.environ.get('CC') or shutil.which('cc')
    if not cxx or not cc:raise ValueError('Host C/C++ compilers required')
    subprocess.run([cc,'-std=c11','-O1','-DCJSON_NESTING_LIMIT=32','-I'+str(ROOT/'components/cjson'),
        '-c',str(ROOT/'components/cjson/cJSON.c'),'-o',str(directory/'cjson.o')],check=True)
    gate=directory/'install-contract'
    subprocess.run([cxx,'-std=c++17','-Wall','-Wextra','-Werror','-O1',
        '-I'+str(directory),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/manifest'),'-I'+str(ROOT/'components/cjson'),
        str(ROOT/'scripts/tests/app_install_contract.cc'),str(ROOT/'main/manifest/manifest_parser.cpp'),
        str(directory/'cjson.o'),'-o',str(gate)],check=True)
    return gate


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app-root',action='append',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--write-support',action='store_true',help='Write audited software support sets in the App repos')
    parser.add_argument('--require-core-update',action='store_true',help='Require the completed Core factory-promotion generation and frozen growth budgets')
    parser.add_argument('--core-build-report',action='append',type=Path,default=[],help='Select actual isolated Core build artifacts for this acceptance; unchanged boards retain their existing verified packages')
    args=parser.parse_args()
    core_builds={}
    priorities={}
    from build_voice_matrix import fingerprint
    current_source=fingerprint()
    for report in args.core_build_report:
        for row in json.loads(report.read_text())['builds']:
            if not row.get('passed') or row.get('diagnostics'):continue
            if row.get('source_sha256')!=current_source:raise ValueError('Selected Core report uses stale source')
            directory=Path(row['path']).resolve()
            if not directory.is_relative_to((ROOT/'dist').resolve()):raise ValueError('Core report path is outside dist')
            priority=1 if row.get('language')=='en' else 0
            if row['board'] not in core_builds or priority>priorities[row['board']]:core_builds[row['board']]=directory;priorities[row['board']]=priority
    results=[]
    grouped={}
    with tempfile.TemporaryDirectory(prefix='xiaoke-app-contract-') as temporary:
        directory=Path(temporary)
        gate=compile_gate(directory)
        def run_gate(metas,profile,board=None,target=None,expected=None,source_table=None):
            path=directory/'index.json'
            path.write_text(json.dumps({'version':2,'apps':metas}))
            command=[str(gate),str(path),board or profile['name'],target or profile['target'],
                str(profile['flash_mb']*0x100000),str(len(metas) if expected is None else expected),
                str(profile['factory_size']),str(profile['app_size_alignment'])]
            if source_table is not None:
                source=directory/'source-table.bin';source.write_bytes(source_table);command.append(str(source))
            subprocess.run(command,
                check=True,stdout=subprocess.DEVNULL)
        for app_root in args.app_root:
            app_root=app_root.resolve()
            paths=sorted((app_root/'dist').glob('**/app.json'))
            if not paths:raise ValueError('No actual App artifacts in '+str(app_root))
            entries=[]
            for path in paths:
                meta,profile,record=verify_package(app_root,path,args.require_core_update,core_builds)
                source=(path.parent/(meta['id']+'.bin')).read_bytes()[0x8000:0x9000]
                run_gate([meta],profile,source_table=source)
                run_gate([meta],profile,board='other-board',expected=0)
                run_gate([meta],profile,target='esp32c3' if profile['target']!='esp32c3' else 'esp32s3',expected=0)
                entries.append(record)
                grouped.setdefault(profile['name'],(profile,[]))[1].append(meta)
            candidates=[]
            if (app_root/'xiaoke/build_app.py').exists():
                candidates=[v['name'] for v in json.loads((app_root/'xiaoke/base-boards.json').read_text())['variants']]
            else:
                for path in sorted((app_root/'main/boards').glob('*/board.json')):
                    port=json.loads(path.read_text())
                    check_port(port,load_base_profile(app_root,port['name']))
                    candidates.append(port['name'])
            validated=[entry['board'] for entry in entries]
            if len(validated)!=len(set(validated)) or not set(validated)<=set(candidates):
                raise ValueError('Duplicate or unimplemented supported board')
            declaration={'schema_version':1,'app':app_root.name,'protocol_version':2,
                'core_catalog_sha256':sha((ROOT/'catalog/base-boards.json').read_bytes()),
                'core_hardware_contract_sha256':sha((app_root/'xiaoke/core-contract.json').read_bytes()),
                'sdk_commit':json.loads((ROOT/'contracts/sdk-lock.json').read_text())['commit'],
                'software_validated_variants':validated,'candidate_variants_without_validated_package':sorted(set(candidates)-set(validated)),
                'hardware_verified_variants':[], 'packages':entries}
            results.append(declaration)
        coexist=[]
        for name,(profile,metas) in grouped.items():
            if len(metas)>1:
                run_gate(metas,profile)
                coexist.append({'board':name,'apps':[m['id'] for m in metas]})
        report={'schema_version':1,'scope':'xiaoke-esp32-launcher',
            'apps':results,'coexistence_allocation':coexist,
            'checks':['Core subset and export provenance','exact compiled board/target/Flash/PSRAM/exit identity and silicon revision range',
                'locked IDF 6.1 image','merged/raw/resource SHA256','ESP checksum and appended digest',
                'source partition table','native Xiaozhi asset checksum','matching Core artifact and effective SDK/Flash/PSRAM configuration',
                'production Core manifest acceptance and wrong-board/target rejection',
                'production source-table geometry against actual protected Core recovery boundaries',
                'production dynamic pool allocation with actual factory and App length alignment'],
            'hardware_verified':False,'live_cloud_verified':False,'flashed':False,'hub_modified':False}
        if args.require_core_update:
            report['checks'].append('Core factory promotion generation and frozen per-board growth budget')
        # Publish support claims only after every package and coexistence check succeeds.
        if args.write_support:
            for app_root,declaration in zip(args.app_root,results):
                (app_root/'xiaoke/compatibility.json').write_text(json.dumps(declaration,indent=2)+'\n')
        args.output.write_text(json.dumps(report,indent=2)+'\n')
        print('Verified',sum(len(app['packages']) for app in results),'App packages;',len(coexist),'coexistence layouts')


if __name__=='__main__':main()

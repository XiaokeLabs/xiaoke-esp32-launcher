#!/usr/bin/env python3
"""Build exact Base audio variants, at most two at once; never flash hardware."""
import argparse, concurrent.futures, datetime, hashlib, json, os, shutil, subprocess, sys, threading, time
from pathlib import Path
from verify_voice_packages import verify
ROOT=Path(__file__).resolve().parents[1]
def source_files():
 from package_ui_licenses import inputs as license_inputs
 files=sorted(p for base in ['main','contracts','optional_components/esp_codec_dev'] for p in (ROOT/base).rglob('*') if p.is_file() and (p.suffix in {'.cpp','.cc','.c','.h','.hpp','.cmake','.json','.defaults','.yml','.yaml','.html','.css','.js','.gz'} or p.name in {'CMakeLists.txt','Kconfig'} or p.name.startswith('Kconfig.')))
 files += [ROOT/'CMakeLists.txt',ROOT/'sdkconfig.defaults',ROOT/'scripts/build_board.py',ROOT/'scripts/package_base.py',ROOT/'scripts/board_usage.py',ROOT/'scripts/board_ui_tree.py',ROOT/'scripts/ui_screen_class.py',ROOT/'catalog/button-names.json',ROOT/'catalog/device-columns.json']
 files += list((ROOT/'contracts').glob('*.py'))
 files += [ROOT/'scripts/public_board_matrix.py']
 # ESP translations are build-local generated sources, so their locale inputs
 # and generator must participate in resume checks independently of main/.
 files += list((ROOT/'i18n/locales').glob('*.json'))
 files += [ROOT/'i18n/scripts/gen_device_i18n.py', ROOT/'scripts/generate_language_font.py',
           ROOT/'scripts/generate_ui_symbols.py', ROOT/'scripts/font_cmap.py',
           ROOT/'scripts/compress_base_font.py']
 # Legal text and the pinned ASCII snapshot affect generated firmware bytes,
 # even when no C++ source changed. Resume must rebuild after either changes.
 files += [ROOT/'scripts/package_ui_licenses.py', ROOT/'scripts/generate_ascii_font.py',
           ROOT/'main/ui/fonts/upstream/adafruit-glcdfont.c.txt']
 files += license_inputs(ROOT)
 # Component Manager rewrites dependencies.lock's target/manifest fields as
 # different chips configure concurrently. The SDK commit is verified by each
 # build; hash the actual source manifests above, not this generated lock.
 return sorted(set(files))
def fingerprint():
 h=hashlib.sha256()
 for p in source_files():h.update(str(p.relative_to(ROOT)).encode()+b'\0'+p.read_bytes()+b'\0')
 return h.hexdigest()
def main():
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('boards',nargs='*');parser.add_argument('--jobs',type=int,choices=[1,2],default=2)
 parser.add_argument('--report',type=Path,default=ROOT/'dist/voice-matrix-builds.json')
 parser.add_argument('--resume',action='store_true');parser.add_argument('--clean-new-objects',action='store_true')
 parser.add_argument('--log-dir',type=Path,default=ROOT/'.cache/voice-build-logs')
 parser.add_argument('--provision-factory-tiers',action='store_true',help='First-release full recovery only: select larger reviewed tier from a freshly linked image if 128KiB reserve no longer fits')
 parser.add_argument('--shared-workers',action='store_true',help='Reuse two isolated SDK directories while exporting all per-board evidence')
 args=parser.parse_args()
 if args.shared_workers and os.name=='posix':
  import fcntl
  lock_path=ROOT/'.cache/base-workers/matrix.lock'
  lock_path.parent.mkdir(parents=True,exist_ok=True)
  matrix_lock=lock_path.open('a')
  try:
   fcntl.flock(matrix_lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
  except BlockingIOError:
   parser.error('Another Core matrix is using the shared SDK build directories')
 catalog={v['name']:v for v in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']}
 names=args.boards or list(catalog)
 if len(names)!=len(set(names)) or any(n not in catalog for n in names):parser.error('choose unique exact catalog variants')
 source=fingerprint();old={}
 if args.resume and args.report.exists():old={r['variant']:r for r in json.loads(args.report.read_text()).get('builds',[])}
 results=[];pending=[];logs=args.log_dir.resolve();logs.mkdir(parents=True,exist_ok=True)
 budget_lock=threading.Lock()
 worker_ids={}
 def budget(n):return json.loads((ROOT/'catalog/factory-budgets.json').read_text())['variants'][n]
 for n in names:
  prior=old.get(n)
  if prior and prior.get('status')=='passed' and prior.get('source_sha256')==source and prior.get('factory_budget')==budget(n):
   try:
    if verify([n])[0]==prior['package']:results.append(prior);continue
   except (OSError,AssertionError,ValueError,KeyError):pass
  pending.append(n)
 if args.shared_workers:
  # Check every architecture early, then keep targets grouped for cache reuse.
  first_by_target = {}
  for name in sorted(pending):
   first_by_target.setdefault(catalog[name]['target'], name)
  first = set(first_by_target.values())
  pending.sort(key=lambda name: (name not in first, catalog[name]['target'], name))
 def save():
  data={'source_hash_scheme':'source-manifests-v8 (single-language locale inputs and generator, physical button labels, screen tree and board usage metadata, embedded HTML/gzip, complete checked-in license inputs, pinned ASCII source, build scripts and per-board frozen factory budget included; generated target lock excluded)','sdk_commit':json.loads((ROOT/'contracts/sdk-lock.json').read_text())['commit'],'source_sha256':source,'requested':names,'builds':sorted(results,key=lambda r:names.index(r['variant'])),'passed':sum(r['status']=='passed' for r in results),'pending':len(names)-len(results),'hardware_verified':False,'live_cloud_verified':False}
  args.report.parent.mkdir(parents=True,exist_ok=True);temp=args.report.with_suffix('.tmp');temp.write_text(json.dumps(data,indent=2)+'\n');temp.replace(args.report)
 save()
 def build(n):
  start=fingerprint();v=catalog[n];directory=ROOT/'build/idf-6.1'/n/f'{v["flash_mb"]}mb';existed=(directory/'build.ninja').exists()
  log=logs/(n+'.log');result={'variant':n,'source_sha256':start,'factory_budget':budget(n),'log':str(log.relative_to(ROOT)),'status':'failed','started':datetime.datetime.now(datetime.timezone.utc).isoformat()}
  if shutil.disk_usage(ROOT).free<2*1024**3:result['error']='less than 2 GiB free; no build started';return result
  env=os.environ.copy();env.pop('IDF_TARGET',None)
  worker=None
  if args.shared_workers:
   with budget_lock:
    ident=threading.get_ident()
    if ident not in worker_ids:worker_ids[ident]=len(worker_ids)
    worker=worker_ids[ident]
   result['worker']=worker
  command=[sys.executable,str(ROOT/'scripts/build_board.py'),n]+([] if worker is None else ['--worker',str(worker)])
  if log.exists():
   history=logs/'history';history.mkdir(exist_ok=True);shutil.copyfile(log,history/(n+'-'+str(time.time_ns())+'.log'))
  with log.open('w') as f:
   launched=time.time()
   code=subprocess.run(command,cwd=ROOT,env=env,stdout=f,stderr=subprocess.STDOUT).returncode
   actual_directory=directory if worker is None else ROOT/'.cache/base-workers'/str(worker)/'build'
   description=actual_directory/'project_description.json'
   raw = actual_directory / json.loads(description.read_text())['app_bin'] if description.is_file() else None
   if code and args.provision_factory_tiers and v['flash_mb']>4 and raw and raw.is_file() and raw.stat().st_mtime>=launched:
    from layout import recommended_factory_size
    from artifact import validate_image
    from app_contract import check_image_digest
    data=raw.read_bytes();validate_image(data,v['target'],0x200000);check_image_digest(data)
    next_size=recommended_factory_size(len(data),v['flash_mb'])
    if next_size>result['factory_budget']['factory_size']:
     with budget_lock:
      path=ROOT/'catalog/factory-budgets.json';policies=json.loads(path.read_text());entry=policies['variants'][n]
      result['factory_tier_review']={'previous':dict(entry),'measured_raw_bytes':len(data),'selected_factory_size':next_size}
      entry.update(factory_size=next_size,measured_baseline_bytes=len(data))
      temporary=path.with_suffix('.tmp');temporary.write_text(json.dumps(policies,indent=2)+'\n');temporary.replace(path)
     f.flush();history=logs/'history';history.mkdir(exist_ok=True);shutil.copyfile(log,history/(n+'-growth-reserve-'+str(time.time_ns())+'.log'))
     result['factory_budget']=budget(n)
     code=subprocess.run(command,cwd=ROOT,env=env,stdout=f,stderr=subprocess.STDOUT).returncode
   result['returncode']=code
   if code==0:
    try:
     result['package']=verify([n])[0]
     if fingerprint()!=start or budget(n)!=result['factory_budget']:result['status']='stale';result['error']='sources or factory budget changed during build'
     else:result['status']='passed'
    except (OSError,AssertionError,ValueError,KeyError) as e:result['error']='package validation: '+str(e)
   if args.clean_new_objects and not existed and result['status']=='passed':
    # Only artifacts created by this invocation; retain dist update/recovery,
    # sdkconfig, CMake state and the build identity/evidence files.
    result['new_objects_cleaned']=subprocess.run(['ninja','-C',str(directory),'-t','clean'],stdout=f,stderr=subprocess.STDOUT).returncode==0
  result['log_sha256']=hashlib.sha256(log.read_bytes()).hexdigest()
  result['finished']=datetime.datetime.now(datetime.timezone.utc).isoformat();return result
 with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
  for future in concurrent.futures.as_completed({pool.submit(build,n):n for n in pending}):
   r=future.result();results.append(r);save();print(f'{len(results)}/{len(names)} {r["variant"]}: {r["status"]}',flush=True)
 save()
 if any(r['status']!='passed' for r in results):sys.exit(1)
if __name__=='__main__':main()

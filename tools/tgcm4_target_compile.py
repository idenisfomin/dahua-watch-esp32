#!/usr/bin/env python3
"""Offline Xtensa compile-only check of TGCM4 security-ON branches; never flash."""
import json,subprocess,shlex,tempfile,os
from pathlib import Path
root=Path(__file__).resolve().parents[1]
cc=json.loads((root/'firmware/esp32s3/build/compile_commands.json').read_text())
out=root/'build/tgcm4-target-compile'
out.mkdir(exist_ok=True)
names=['s3_n1b1_secure_storage.c','s3_tg_secure_cursor.c','s3_tg_owner_auth.c','s3_tg_owner_auth_espidf.c','s3_tg_recovery.c']
defs=['-DCONFIG_SECURE_BOOT_V2_ENABLED=1','-DCONFIG_SECURE_FLASH_ENC_ENABLED=1','-DCONFIG_NVS_ENCRYPTION=1','-DCONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC=1','-DCONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID=0']
for name in names:
 entries=[x for x in cc if Path(x['file']).name==name]
 if not entries: print('MISSING compile command',name);raise SystemExit(1)
 x=entries[0];cmd=shlex.split(x['command'])
 if cmd[0]=='ccache':cmd=cmd[1:]
 for flag in ['-o','-MF','-MT']:
  if flag in cmd:
   i=cmd.index(flag);del cmd[i:i+2]
 cmd=[v for v in cmd if v not in ['-MD','-MMD']]
 cmd+=defs+['-fstack-usage','-o',str(out/(name+'.o'))]
 p=subprocess.run(cmd,cwd=x['directory'],capture_output=True,text=True)
 print(name,'PASS' if p.returncode==0 else 'FAIL')
 if p.returncode:print(p.stderr);raise SystemExit(1)
for p in out.glob('*.su'):
 print(p.name);print(p.read_text())

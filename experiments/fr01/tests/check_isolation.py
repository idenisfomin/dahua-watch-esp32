"""Inspect existing offline build artifacts; never connect to hardware."""
import json
from pathlib import Path
import re
import subprocess

repo = Path(__file__).resolve().parents[3]
for rel, name, experimental in [
    ('firmware/esp32s3', 'dahua_guard_s3_lab', False),
    ('firmware/esp32s3-diagnostic', 'dahua_wifi_diagnostic', False),
    ('experiments/fr01/idf', 'fr01_policy_compile_check', True),
]:
    build = repo / rel / 'build'
    units = json.loads((build / 'compile_commands.json').read_text())
    policy_units = [u for u in units if Path(u['file']).name == 'recovery_policy.c']
    symbols = subprocess.run(
        ['xtensa-esp32s3-elf-nm', str(build / f'{name}.elf')],
        check=True, capture_output=True, text=True).stdout
    if experimental:
        for module in ('ledger.c', 'drain.c'):
            assert sum(Path(u['file']).name == module and '/p2/' in u['file'] for u in units) == 1
        assert re.search(r'\bp2_retry_init$', symbols, re.M)
        assert re.search(r'\bd_init$', symbols, re.M)
        assert sum(Path(u['file']).name == 'freshness.c' and '/p3/' in u['file']
                   for u in units) == 1, 'P3 must be isolated to experimental target'
        assert re.search(r'\bp3_init$', symbols, re.M)
        assert re.search(r'\bp3_probe_result$', symbols, re.M)
        assert sum(Path(u['file']).name == 'coordinator.c' and '/p4/' in u['file']
                   for u in units) == 1, 'P4 must compile once in experiment'
        assert re.search(r'\bp4_init$', symbols, re.M), 'P4 init linked'
        assert re.search(r'\bp4_admit$', symbols, re.M), 'P4 admission linked'
        for unit in ('owner.c','rtos_bridge.c'):
            assert sum(Path(u['file']).name == unit and '/p5/' in u['file']
                       for u in units)==1, 'P5 must compile in experiment only'
        for symbol_name in ('p5_init','p5_poll','p5_rtos_init',
                            'p5_rtos_post','p5_rtos_pump'):
            assert re.search(r'\b'+symbol_name+r'$', symbols, re.M), symbol_name
        for unit in ('lifecycle.c', 'task_adapter.c'):
            assert sum(Path(u['file']).name == unit and '/p6/' in u['file']
                       for u in units)==1, 'P6 only in compile-only target'
        for symbol_name in ('p6_init','p6_step','p6_task_start'):
            assert re.search(r'\b'+symbol_name+r'$', symbols, re.M)
        assert len(policy_units) == 1, 'new target must compile the real policy'
        assert re.search(r'\bfr01_policy_init$', symbols, re.M)
        assert re.search(r'\bfr01_policy_step$', symbols, re.M)
    else:
        assert not re.search(r'\b(p2_\w+|d_init|d_revoke|d_admit|d_complete)\b', symbols)
        assert not re.search(r'\bp3_\w+', symbols), 'P3 leaked to other targets'
        assert not any('/p3/' in u['file'] for u in units)
        assert not re.search(r'\bp4_\w+', symbols), 'P4 leaked to firmware'
        assert not any('/p4/' in u['file'] for u in units)
        assert not re.search(r'\bp5_\w+',symbols), 'P5 leaked into firmware'
        assert not any('/p5/' in u['file'] for u in units)
        assert not re.search(r'\bp6_\w+',symbols), 'P6 leaked into firmware'
        assert not any('/p6/' in u['file'] for u in units)
        assert not policy_units
        assert 'experiments/fr01' not in (build / 'build.ninja').read_text()
        assert not re.search(r'\bfr01_\w+', symbols)
        if rel == 'firmware/esp32s3':
            assert 'esp32s3-diagnostic' not in json.dumps(units)
            assert not re.search(r'\b(controller_boot|controller_pump|DIAG_MARKER|observe)\b', symbols)
    print(f'ISOLATION_PASS {rel} units={len(units)} bin_bytes={(build / (name + ".bin")).stat().st_size}')

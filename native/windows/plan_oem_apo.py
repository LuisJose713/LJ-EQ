"""Read-only Realtek OEM integration review; never emits an installable INF."""
import argparse
import hashlib
import json
import re
from pathlib import Path

NATIVE = '{4e3b829f-02fa-4b9d-b8e3-546623f1f96c}'
CONTEXT = '{8d633d62-6d09-4f5e-957a-5e8c4fab7031}'
EXTERNAL = {'{eacd2258-fcac-4ff4-b36d-419e924a6d79}',
            '{ec1cc9ce-faed-4822-828a-82a81a6f018f}'}
GUID = re.compile(r'\{[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\}', re.I)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def plan(raw, hardware_id):
    require(0 < len(raw) <= 4 * 1024 * 1024, 'invalid INF size')
    text = raw.decode('utf-16' if raw.startswith((b'\xff\xfe', b'\xfe\xff')) else 'cp1252')
    require(bool(re.fullmatch(r'(?:INTELAUDIO|HDAUDIO)\\FUNC_01&VEN_10EC&DEV_[0-9A-F]{4}&SUBSYS_[0-9A-F]{8}', hardware_id, re.I)), 'exact Realtek hardware ID required')
    sections = {}
    active = None
    for original in text.splitlines():
        line = original.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('[') and line.endswith(']'):
            active = line[1:-1].lower()
            require(active not in sections, 'ambiguous duplicate INF section')
            sections[active] = []
        elif active is not None:
            sections[active].append(line)
    models = [m for name, lines in sections.items() if name.startswith('deviceextensions.ntamd64.')
              for line in lines if '=' in line for m in [line.split('=', 1)[1].strip().split(',')]
              if len(m) == 2 and m[1].strip().lower() == hardware_id.lower()]
    require(len(models) == 1, 'exactly one matching model required')
    install = models[0][0].strip().lower()
    require(install in ('deviceextension_install', 'deviceextension_wohsa_install'), 'unreviewed install section')
    require(sections.get(install) == ['AddReg = IntcAzAudModelAddReg'], 'unreviewed AddReg mapping')
    component = install + '.components'
    require(component in sections and any(re.fullmatch(r'AddComponent\s*=\s*RealtekAPO,,RealtekAPO_Install', line, re.I) for line in sections[component]), 'missing OEM APO component')
    strings = {}
    for line in sections.get('strings', []):
        if '=' in line:
            name, value = line.split('=', 1)
            name = name.strip().lower()
            require(name not in strings, 'ambiguous Strings key')
            strings[name] = value.strip().strip('"')
    prefix = r'HKR,InterfaceSetting\SysCustomizedFx\FX\0'
    chain_prefix = prefix + ',%PKEY_CompositeFX_EndpointEffectClsid%,%REG_MULTI_SZ%,'
    lines = sections.get('intcazaudmodeladdreg', [])
    chains = [line for line in lines if line.lower().startswith(chain_prefix.lower())]
    require(len(chains) == 1, 'expected one render endpoint composite chain')
    require(strings.get('pkey_compositefx_endpointeffectclsid', '').lower() == '{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},15', 'wrong EFX property key')
    require(strings.get('reg_multi_sz', '').lower() == '0x00010000', 'wrong list type')
    chain = []
    for value in chains[0][len(chain_prefix):].split(','):
        value = value.strip()
        require(value.startswith('%') and value.endswith('%'), 'unexpected effect token')
        guid = strings.get(value[1:-1].lower(), '').lower()
        require(bool(GUID.fullmatch(guid)), 'unresolved effect CLSID')
        chain.append(guid)
    require(len(chain) == len(set(chain)) and NATIVE not in chain and not EXTERNAL.intersection(chain), 'duplicate or competing EQ in OEM chain')
    require(NATIVE not in text.lower() and CONTEXT not in text.lower(), 'LJ-EQ already declared')
    require(any(line.lower().startswith((prefix + r'\%REALTEK_APO_CONTEXT_GUID%,%PKEY_FX_Association%').lower()) for line in lines), 'OEM CAPX context not established')
    return {'status': 'REVIEW_ONLY_NOT_INSTALLABLE', 'oem_sha256': hashlib.sha256(raw).hexdigest(),
            'hardware_id': hardware_id, 'install_section': install,
            'render_addreg_section': 'IntcAzAudModelAddReg',
            'original_efx_chain': chain, 'proposed_efx_chain': chain + [NATIVE],
            'replace_render_line': {'before': chains[0], 'after': chains[0] + ',' + NATIVE},
            'add_render_context_line': prefix + '\\' + CONTEXT + ',%PKEY_FX_Association%,,%KSNODETYPE_ANY%',
            'add_component_section': component,
            'add_component_line': 'AddComponent = LJEQAPO,,LJEQAPO_Install',
            'component_registration': ['[LJEQAPO_Install]', 'ComponentIDs = VEN_LJEQ&CID_LAB_APO', 'Description = "LJ-EQ Native Audio Engine"'],
            'blockers': ['Verify actual endpoint topology and full current FX chain, including SFX/MFX/offload.', 'Confirm OEM approval, CAPX user context provisioning and access.', 'Produce separate supported extension and signed component packages; validate WDK and rollback.', 'Run physical 16-band playback acceptance. Do not install this review plan.']}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('inf', type=Path)
    parser.add_argument('hardware_id')
    args = parser.parse_args()
    try:
        require(args.inf.stat().st_size <= 4 * 1024 * 1024, 'INF exceeds size limit')
        print(json.dumps(plan(args.inf.read_bytes(), args.hardware_id), indent=2))
    except (OSError, ValueError, UnicodeError) as exc:
        parser.exit(2, f'BLOCKED: {exc}\n')

"""Developer-only comparison of an OEM INF and a saved native preflight.
Never writes an INF, registers an APO, or authorizes deployment.
"""
import argparse
import hashlib
import json
import re
import zipfile
from pathlib import Path
from plan_oem_apo import EXTERNAL, NATIVE, plan
from oem_review_patch import scoped_render_review

GUID = re.compile(r'\{[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\}', re.I)
KEYS = {13: 'streameffectclsid', 14: 'modeeffectclsid', 15: 'endpointeffectclsid'}
FX_RECHECK = 'FX slot evidence and audio protection rechecked (read-only).'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def compare(raw, report, group, expected_sha256, expected_endpoint, hardware_id):
    require(0 < len(raw) <= 4 * 1024 * 1024 and 0 < len(report) <= 1024 * 1024,
            'review input outside bounds')
    require(re.fullmatch(r'[0-9a-f]{64}', expected_sha256, re.I) and
            hashlib.sha256(raw).hexdigest() == expected_sha256.casefold(),
            'OEM INF digest differs from reviewed candidate')
    require(re.fullmatch(r'\{0\.0\.0\.00000000\}\.' + GUID.pattern, expected_endpoint, re.I),
            'exact render endpoint required')
    report = '\n'.join(report.splitlines())
    endpoints = re.findall(r'^Endpoint: (.+)$', report, re.M)
    require(len(endpoints) == 1 and endpoints[0].casefold() == expected_endpoint.casefold(),
            'different or ambiguous preflight endpoint')
    require(group in ('SysCustomizedFx', 'SysCustomizedFx_4'), 'unreviewed group')
    # Re-run the narrow model/installation review against the exact same
    # INF bytes. A matching digest and endpoint alone do not bind a model.
    candidate = plan(raw, hardware_id)
    require(candidate['render_group'] == group, 'different reviewed render group')
    hardware = re.findall(r'^Hardware ID: (.+)$', report, re.M)
    require(hardware and len(hardware) <= 64 and
            len({item.casefold() for item in hardware}) == len(hardware) and
            hardware_id.casefold() in {item.casefold() for item in hardware},
            'hardware ID missing or ambiguous in preflight')
    text = raw.decode('utf-16' if raw.startswith((b'\xff\xfe', b'\xfe\xff')) else 'cp1252')
    sections = {}
    current = None
    for line in text.splitlines():
        line = line.split(';', 1)[0].strip()
        if line.startswith('[') and line.endswith(']'):
            current = line[1:-1].casefold()
            require(current not in sections, 'duplicate INF section')
            sections[current] = []
        elif line and current is not None:
            sections[current].append(line)
    strings = {}
    for line in sections.get('strings', []):
        if '=' in line:
            k, v = line.split('=', 1)
            k = k.strip().casefold()
            require(k not in strings, 'duplicate string')
            strings[k] = v.strip().strip('"')
    lines = sections.get('intcazaudmodeladdreg', [])
    prefix = rf'HKR,InterfaceSetting\{group}\FX\0'.casefold()
    mapping = re.compile(r'^HKR,InterfaceSetting,([^,]+),0x10008,"' + re.escape(group) + r'"$', re.I)
    topologies = [m[1] for line in lines if (m := mapping.fullmatch(line))]
    require(topologies and len({v.casefold() for v in topologies}) == len(topologies), 'missing or duplicate topology mapping')
    declared = {}
    for slot, key in KEYS.items():
        token = 'pkey_compositefx_' + key
        require(strings.get(token, '').casefold() == '{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},' + str(slot), 'wrong FX key')
        require(strings.get('reg_multi_sz', '').casefold() == '0x00010000', 'wrong FX list type')
        start = prefix + ',%' + token + '%,%reg_multi_sz%,'
        rows = [line[len(start):] for line in lines if line.casefold().startswith(start)]
        require(len(rows) == 1, 'missing or ambiguous OEM FX chain')
        values = []
        for item in rows[0].split(','):
            item = item.strip()
            require(item.startswith('%') and item.endswith('%'), 'unknown FX token')
            value = strings.get(item[1:-1].casefold(), '').casefold()
            require(GUID.fullmatch(value), 'unresolved FX CLSID')
            values.append(value)
        require(len(set(values)) == len(values), 'duplicate OEM FX CLSID')
        declared[slot] = values
    inventories = re.findall(r'^Legacy FX inventory complete: (.+)$', report, re.M)
    require(len(inventories) == 1 and inventories[0].startswith('yes;') and
            report.splitlines().count('Default active render endpoint revalidated after inspection.') == 1 and
            not re.search(r'(?im)^.*(?:discard this report|invalidated:|preflight aborted).*$' , report),
            'incomplete or stale preflight')
    links = re.findall(r'^Connected MEDIA interface \(present/enabled, exact match\): (.+)$', report, re.M)
    require(len(links) == 1 and links[0].startswith('\\\\?\\'), 'exact MEDIA link not recorded')
    topology = links[0].rsplit('\\', 1)[-1].strip()
    require(topology.casefold() in {v.casefold() for v in topologies}, 'topology outside reviewed group')
    live = {}
    rechecked = False
    for line in report.splitlines():
        # Current preflight emits this exact footer. Older reports have
        # only the endpoint revalidation. Never skip malformed FX rows.
        if line == FX_RECHECK:
            require(not rechecked, 'duplicate FX recheck')
            rechecked = True
            continue
        if not line.startswith('FX slot '):
            continue
        require(not rechecked, 'FX slot after final recheck')
        m = re.fullmatch(r'FX slot (1|2|5|6|7|13|14|15): (\{[^}]+\})(?: \([^)]*\))?', line)
        require(m and GUID.fullmatch(m[2]), 'malformed live FX slot')
        live.setdefault(int(m[1]), []).append(m[2].casefold())
    matches = {slot: live.get(slot, []) == chain for slot, chain in declared.items()}
    legacy = sorted(set(live) & {1, 2, 5, 6, 7})
    blockers = ['signed OEM-authorized deployment and physical acceptance not established',
                'offload, capture and other endpoints not validated by this comparison']
    if not all(matches.values()):
        blockers.append('live composite chain differs from OEM declaration')
    if legacy:
        blockers.append('legacy FX overlap; preserve current route')
    scoped_patch = None
    if candidate['requires_scoped_review']:
        blockers.append('shared OEM section; validate a dedicated render mapping with the manufacturer')
        # Use the exact MEDIA interface recorded by preflight, never just
        # its last path segment. This binds a review, not a Windows device.
        interface = (r'\\\\\?\\' + re.escape(hardware_id.replace('\\', '#')) +
                     r'(?:&REV_[0-9a-f]{4})?#[^#\\]+#\{6994ad04-93ef-11d0-a3cc-00a0c9223196\}\\' +
                     re.escape(topology))
        if not rechecked or not re.fullmatch(interface, links[0], re.I):
            blockers.append('missing FX recheck or unbound MEDIA interface')
        elif NATIVE in {value for ids in live.values() for value in ids} or any(
                EXTERNAL.intersection(ids) for ids in declared.values()):
            blockers.append('native or competing effect in the proposed path')
        elif all(matches.values()):
            require(strings.get('pkey_fx_association', '').casefold() ==
                    '{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},0' and
                    strings.get('ksnodetype_any') == '{00000000-0000-0000-0000-000000000000}',
                    'unverified CAPX association')
            scoped_patch = scoped_render_review(text, sections, candidate, topology)
    return {'status': 'REVIEW_ONLY_NOT_INSTALLABLE', 'topology': topology,
            'declared_topology_count': len(topologies), 'ordered_slot_matches': matches,
            'scoped_review_patch': scoped_patch, 'legacy_slots_present': legacy,
            'equalizer_apo_slots': sorted(slot for slot, ids in live.items() if EXTERNAL.intersection(ids)),
            'blockers': blockers, 'installation_authorized': False}


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('backup', type=Path)
    p.add_argument('entry', help='exact previously reviewed archive INF entry')
    p.add_argument('preflight', type=Path)
    p.add_argument('--group', required=True)
    p.add_argument('--expected-sha256', required=True, help='OEM INF digest from the prior backup review')
    p.add_argument('--endpoint', required=True, help='Exact previously reviewed render MMDevice ID')
    p.add_argument('--hardware-id', required=True, help='Exact Realtek model hardware ID from the backup review')
    args = p.parse_args()
    try:
        require(args.preflight.stat().st_size <= 1024 * 1024, 'preflight exceeds bound')
        with zipfile.ZipFile(args.backup) as archive:
            entries = [i for i in archive.infolist() if i.filename == args.entry and not i.is_dir()]
            require(len(entries) == 1 and 0 < entries[0].file_size <= 4 * 1024 * 1024, 'ambiguous or oversized INF entry')
            raw = archive.read(entries[0])
        print(json.dumps(compare(raw, args.preflight.read_text(encoding='utf-8-sig'), args.group, args.expected_sha256, args.endpoint, args.hardware_id), indent=2))
    except (OSError, ValueError, UnicodeError, zipfile.BadZipFile, RuntimeError) as exc:
        p.exit(2, f'BLOCKED: {exc}\n')

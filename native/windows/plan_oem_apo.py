"""Read-only Realtek OEM integration review; never emits an installable INF."""
import argparse
import hashlib
import json
import re
import zipfile
from pathlib import Path
from oem_review_patch import extension_review_patch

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
    all_models = [line.split('=', 1)[1].strip().split(',')
                  for name, lines in sections.items() if name.startswith('deviceextensions.ntamd64.')
                  for line in lines if '=' in line]
    models = [m for m in all_models if len(m) == 2 and m[1].strip().lower() == hardware_id.lower()]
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
    # Recognize the reviewed Realtek layouts explicitly. A shared render
    # configuration can cover many outputs; a match is never authority
    # to change all those endpoints. Capture paths are never candidates.
    lines = sections.get('intcazaudmodeladdreg', [])
    matches = []
    for group in ('SysCustomizedFx', 'SysCustomizedFx_4'):
        prefix = rf'HKR,InterfaceSetting\{group}\FX\0'
        chain_prefix = prefix + ',%PKEY_CompositeFX_EndpointEffectClsid%,%REG_MULTI_SZ%,'
        for line in lines:
            if line.lower().startswith(chain_prefix.lower()):
                matches.append((group, prefix, chain_prefix, line))
    require(len(matches) == 1, 'expected one reviewed render endpoint composite chain')
    group, prefix, chain_prefix, chain_line = matches[0]
    chains = [chain_line]
    # Enumerate every topology that references this group, rather than
    # treating a shared group as a single physical endpoint.
    topology = re.compile(r'^HKR,InterfaceSetting,([^,]+),0x10008,"' + re.escape(group) + r'"$', re.I)
    render_topologies = [m.group(1) for line in lines if (m := topology.fullmatch(line))]
    if group == 'SysCustomizedFx_4':
        require(render_topologies, 'shared render group lacks reviewed topology mapping')
    require(len({item.casefold() for item in render_topologies}) == len(render_topologies), 'duplicate render topology mapping')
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
    review = {'status': 'REVIEW_ONLY_NOT_INSTALLABLE', 'oem_sha256': hashlib.sha256(raw).hexdigest(),
            'hardware_id': hardware_id, 'install_section': install,
            'render_addreg_section': 'IntcAzAudModelAddReg',
            'render_group': group, 'render_topologies': render_topologies,
            'shared_render_group': len(render_topologies) > 1,
            'model_count': len(all_models),
            'requires_scoped_review': len(render_topologies) > 1 or len(all_models) > 1,
            'original_efx_chain': chain, 'proposed_efx_chain': chain + [NATIVE],
            'replace_render_line': {'before': chains[0], 'after': chains[0] + ',' + NATIVE},
            'add_render_context_line': prefix + '\\' + CONTEXT + ',%PKEY_FX_Association%,,%KSNODETYPE_ANY%',
            'add_render_user_store_line': prefix + '\\' + CONTEXT + r'\User,,,',
            'add_render_volatile_store_line': prefix + '\\' + CONTEXT + r'\Volatile,,,',
            'add_component_section': component,
            'add_component_line': 'AddComponent = LJEQAPO,,LJEQAPO_Install',
            'component_registration': ['[LJEQAPO_Install]', 'ComponentIDs = VEN_LJEQ&CID_LAB_APO', 'Description = "LJ-EQ Native Audio Engine"'],
            'blockers': ['Verify actual endpoint topology and full current FX chain, including SFX/MFX/offload. A shared render group may affect other outputs.', 'Confirm OEM approval, CAPX user context provisioning and access.', 'Produce separate supported extension and signed component packages; validate WDK and rollback.', 'Run physical 16-band playback acceptance. Do not install this review plan.']}
    # A broad EFX edit would change all models or sibling topologies at once.
    # A shared source needs a bound live comparison before drafting any diff.
    if review['requires_scoped_review']:
        review['review_patch'] = None
        review['blockers'].append('Shared source. Match one render reference and model before proposing changes.')
    else:
        review['review_patch'] = extension_review_patch(text, review)
    return review



def reconcile_pnp_snapshot(rows, report, hardware_id):
    """Review-only reconciliation. Never use localized text to authorize deployment."""
    require(0 < len(report) <= 1024 * 1024, 'invalid PnP report length')
    # Support the reviewed English and Spanish PnPUtil output, including
    # the OEM console encoding of accented letters. Fail closed otherwise.
    heading = re.split(r'(?im)^\s*(?:Matching Drivers|Controladores coincidentes):[ \t]*$', report)
    require(len(heading) == 2, 'unrecognized matching-drivers report')
    header, body = heading
    base_pattern = r'(?:Driver Name|Nombre del controlador)'
    base = re.findall(r'(?im)^[ \t]*' + base_pattern + r':[ \t]*(oem\d+\.inf)[ \t]*$', header)
    ext = re.findall(r'(?im)^[ \t]*(?:Extension Driver Names|Nombres de los controladores de extensi.n):[ \t]*(oem\d+\.inf(?:[ \t]*\r?\n[ \t]+oem\d+\.inf)*)[ \t]*$', header)
    instance = re.findall(r'(?im)^[ \t]*(?:Instance ID|Id\. de instancia):[ \t]*(\S+)[ \t]*$', header)
    require(len(base) == len(ext) == len(instance) == 1, 'incomplete installed driver header')
    require(instance[0].casefold().startswith(hardware_id.casefold() + '&rev_') or
            instance[0].casefold().startswith(hardware_id.casefold() + '\\'), 'different device snapshot')
    extensions = [x.casefold() for x in re.findall(r'oem\d+\.inf', ext[0], re.I)]
    installed = {base[0].casefold(), *extensions}
    require(len(installed) == len(extensions) + 1, 'ambiguous installed driver names')
    parts = re.split(r'(?im)^[ \t]*' + base_pattern + r':[ \t]*(oem\d+\.inf)[ \t]*\r?$', body)
    records = {}
    for i in range(1, len(parts), 2):
        name, block = parts[i].casefold(), parts[i + 1]
        require(name not in records, 'duplicate matching driver')
        def value(label):
            matches = re.findall(r'(?im)^[ \t]*(?:' + label + r'):[ \t]*(.+?)[ \t]*\r?$', block)
            return matches[0].strip() if len(matches) == 1 else None
        matched = value(r'Matching Device ID|Id\. de dispositivo coincidente')
        version = value(r'Driver Version|Versi.n del controlador')
        state = value(r'Driver Status|Estado del controlador')
        extension = value(r'Extension ID|Id\. de extensi.n')
        require(matched and matched.casefold() == hardware_id.casefold() and version and state,
                'incomplete or different matching driver identity')
        records[name] = (extension, version.split()[-1], state.casefold())
    by_name = {}
    for row in rows:
        name = row['file'].replace('\\', '/').rsplit('/', 1)[-1].casefold()
        require(name not in by_name, 'duplicate published INF basename')
        by_name[name] = row
    require(installed <= by_name.keys() and installed <= records.keys(), 'installed INF missing from backup or report')
    # The report describes every matching package, not just installed ones.
    # Missing even a noninstalled candidate can conceal an OEM conflict.
    require(records.keys() == by_name.keys(), 'matching driver inventory differs from backup')
    eligible = []
    excluded = []
    for name, row in by_name.items():
        require(name in records, 'matching INF not accounted for in snapshot')
        extension, version, state = records[name]
        require((extension or '').casefold() == (row['extension_id'] or '').casefold(),
                'extension ID differs from snapshot')
        require(row['driver_version'] and row['driver_version'].split(',')[-1].strip() == version,
                'driver version differs from snapshot')
        flags = {item.strip() for item in state.split('/')}
        if name in installed:
            require(('installed' in flags or 'instalado' in flags) and not
                    ({'outranked', 'superseded', 'superado'} & flags), 'installed status disagreement')
            require((name in extensions) == ((row['class'] or '').casefold() == 'extension'),
                    'installed driver class disagreement')
            row['snapshot_status'] = 'installed'
            eligible.append(row)
        else:
            require((row['class'] or '').casefold() == 'extension' and extension and
                    ({'outranked', 'superseded', 'superado'} & flags) and not
                    ({'installed', 'instalado'} & flags), 'unaccounted matching package')
            replacement = [x for x in extensions if records[x][0] and
                           records[x][0].casefold() == extension.casefold()]
            require(len(replacement) == 1, 'superseded extension has no unique installed replacement')
            row['snapshot_status'] = 'superseded'
            excluded.append(row['file'])
    return eligible, excluded


def review_backup(path, hardware_id, pnp_report=None):
    """Inspect bounded OEM INF backups without extracting or modifying any file."""
    require(bool(re.fullmatch(r'(?:INTELAUDIO|HDAUDIO)\\FUNC_01&VEN_10EC&DEV_[0-9A-F]{4}&SUBSYS_[0-9A-F]{8}', hardware_id, re.I)), 'exact Realtek hardware ID required')
    rows = []
    candidates = []
    with zipfile.ZipFile(path) as archive:
        entries = [i for i in archive.infolist() if not i.is_dir() and i.filename.lower().endswith('.inf')]
        require(0 < len(entries) <= 128, 'unsupported INF inventory size')
        require(sum(i.file_size for i in entries) <= 64 * 1024 * 1024, 'INF inventory exceeds size limit')
        seen = set()
        for item in entries:
            require(0 < item.file_size <= 8 * 1024 * 1024, 'INF exceeds review limit')
            require(item.filename.casefold() not in seen, 'duplicate INF archive entry')
            seen.add(item.filename.casefold())
            raw = archive.read(item)
            require(len(raw) == item.file_size, 'invalid archive size')
            text = raw.decode('utf-16' if raw.startswith((b'\xff\xfe', b'\xfe\xff')) else 'cp1252')
            lines = [line.split(';', 1)[0].strip() for line in text.splitlines()]
            matched = [line for line in lines if '=' in line and
                       any(token.strip().strip('"').casefold() == hardware_id.casefold()
                           for token in line.split('=', 1)[1].split(','))]
            if not matched:
                continue
            def field(name):
                values = [line.split('=', 1)[1].strip().strip('"') for line in lines
                          if '=' in line and line.split('=', 1)[0].strip().casefold() == name.casefold()]
                return values[0] if len(values) == 1 else None
            efx = any('pkey_compositefx_endpointeffectclsid' in line.casefold() or
                      '{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},15' in line.casefold()
                      for line in lines)
            row = {'file': item.filename, 'sha256': hashlib.sha256(raw).hexdigest(),
                   'class': field('Class'), 'extension_id': field('ExtensionId'),
                   'driver_version': field('DriverVer'), 'matching_models': len(matched),
                   'mentions_composite_efx': efx,
                   'mentions_capx_association': any('fx_association' in line.casefold() for line in lines)}
            try:
                candidate = plan(raw, hardware_id)
                candidate['source_archive_entry'] = item.filename
                candidates.append((row, candidate))
                row['plan_status'] = 'review_candidate'
            except (ValueError, UnicodeError) as exc:
                row['plan_status'] = 'not_recognized'
                row['reason'] = str(exc)
            rows.append(row)
    require(rows, 'no exact matching INF in backup')
    # An unrecognized extension mentioning the same setting is a conflict
    # candidate, not permission to change it. No deterministic ordering is
    # guaranteed between separate extension INFs.
    eligible, excluded = reconcile_pnp_snapshot(rows, pnp_report, hardware_id) if pnp_report is not None else (rows, [])
    candidates = [(row, candidate) for row, candidate in candidates if row in eligible]
    ids = [row['extension_id'].casefold() for row in eligible if row['extension_id']]
    conflicts = [row['file'] for row in eligible if row['mentions_composite_efx'] and
                 row['plan_status'] != 'review_candidate']
    ambiguous = len(candidates) != 1 or len(ids) != len(set(ids)) or bool(conflicts)
    return {'status': 'BLOCKED_AMBIGUOUS' if ambiguous else 'REVIEW_ONLY_NOT_INSTALLABLE',
            'matching_infs': rows, 'possible_efx_conflicts': conflicts,
            'pnp_snapshot_used': pnp_report is not None, 'superseded_extensions': excluded,
            'candidate': None if ambiguous else candidates[0][1],
            'limitations': ['This is an offline backup, not proof of current driver configuration.',
                            'Do not create a second extension that overrides an OEM setting.',
                            'OEM-authorized integration, signed packages and physical tests remain required.']}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('inf', type=Path)
    parser.add_argument('hardware_id')
    parser.add_argument('--backup', action='store_true', help='Review all matching INFs in a ZIP without extraction')
    parser.add_argument('--pnp-drivers', type=Path, help='Reconcile a matching-drivers.txt snapshot in backup review only')
    args = parser.parse_args()
    try:
        if args.backup:
            report = None
            if args.pnp_drivers:
                require(args.pnp_drivers.stat().st_size <= 1024 * 1024, 'PnP report exceeds review limit')
                report = args.pnp_drivers.read_text(encoding='utf-8-sig')
            print(json.dumps(review_backup(args.inf, args.hardware_id, report), indent=2))
        else:
            require(not args.pnp_drivers, '--pnp-drivers requires --backup')
            require(args.inf.stat().st_size <= 4 * 1024 * 1024, 'INF exceeds size limit')
            print(json.dumps(plan(args.inf.read_bytes(), args.hardware_id), indent=2))
    except (OSError, ValueError, UnicodeError, zipfile.BadZipFile, RuntimeError) as exc:
        parser.exit(2, f'BLOCKED: {exc}\n')

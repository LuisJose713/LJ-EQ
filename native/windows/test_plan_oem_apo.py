"""Synthetic backup tests: no OEM files, device installation or signing."""
import hashlib
import tempfile
import unittest
import zipfile
from pathlib import Path
from plan_oem_apo import plan, review_backup, reconcile_pnp_snapshot
from test_oem_review_patch import ReviewPatchTests
from review_oem_live import compare

HARDWARE = r'INTELAUDIO\FUNC_01&VEN_10EC&DEV_1234&SUBSYS_12345678'
BASE = r'''
[Version]
Class=Extension
ExtensionId={11111111-1111-1111-1111-111111111111}
DriverVer=01/01/2025,1.0.0.0
[DeviceExtensions.NTamd64.10.0]
%Device%=DeviceExtension_Install,HARDWARE
[DeviceExtension_Install]
AddReg = IntcAzAudModelAddReg
[DeviceExtension_Install.Components]
AddComponent = RealtekAPO,,RealtekAPO_Install
[IntcAzAudModelAddReg]
HKR,InterfaceSetting\SysCustomizedFx\FX\0,%PKEY_CompositeFX_EndpointEffectClsid%,%REG_MULTI_SZ%,%OEM_EFX%
HKR,InterfaceSetting\SysCustomizedFx\FX\0\%REALTEK_APO_CONTEXT_GUID%,%PKEY_FX_Association%,,%KSNODETYPE_ANY%
[Strings]
PKEY_CompositeFX_EndpointEffectClsid="{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},15"
REG_MULTI_SZ=0x00010000
OEM_EFX="{22222222-2222-2222-2222-222222222222}"
'''.replace('HARDWARE', HARDWARE)
OTHER = r'''
[Version]
Class=Extension
ExtensionId={33333333-3333-3333-3333-333333333333}
[Models.NTamd64]
%Device%=Install,HARDWARE
'''.replace('HARDWARE', HARDWARE)


class BackupReview(unittest.TestCase):
    def review(self, extra):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'backup.zip'
            with zipfile.ZipFile(path, 'w') as archive:
                archive.writestr('base.inf', BASE)
                for name, content in extra:
                    archive.writestr(name, content)
            return review_backup(path, HARDWARE)

    def test_single_candidate_with_unrelated_extension(self):
        result = self.review([('other.inf', OTHER)])
        self.assertEqual(result['status'], 'REVIEW_ONLY_NOT_INSTALLABLE')
        self.assertEqual(len(result['matching_infs']), 2)
        self.assertEqual(result['candidate']['proposed_efx_chain'][:-1],
                         result['candidate']['original_efx_chain'])

    def test_capx_user_store_in_same_context(self):
        candidate = self.review([])['candidate']
        context = r'HKR,InterfaceSetting\SysCustomizedFx\FX\0\{8d633d62-6d09-4f5e-957a-5e8c4fab7031}'
        self.assertEqual(candidate['add_render_context_line'],
                         context + ',%PKEY_FX_Association%,,%KSNODETYPE_ANY%')
        self.assertEqual(candidate['add_render_user_store_line'], context + r'\User,,,')
        self.assertEqual(candidate['status'], 'REVIEW_ONLY_NOT_INSTALLABLE')

    def test_review_patch_is_bound_to_backup_candidate(self):
        candidate = self.review([])['candidate']
        self.assertEqual(candidate['source_archive_entry'], 'base.inf')
        patch = candidate['review_patch']
        self.assertIn('+' + candidate['replace_render_line']['after'], patch)
        self.assertIn('+' + candidate['add_render_context_line'], patch)
        self.assertIn('+' + candidate['add_render_user_store_line'], patch)
        self.assertIn('+' + candidate['add_component_line'], patch)

    def test_numbered_render_group_is_review_only(self):
        numbered = BASE.replace('SysCustomizedFx', 'SysCustomizedFx_4').replace(
            '[IntcAzAudModelAddReg]',
            '[IntcAzAudModelAddReg]\n'
            'HKR,InterfaceSetting,PrimaryLineOutTopo,0x10008,"SysCustomizedFx_4"\n'
            'HKR,InterfaceSetting,FrontPanelHeadphoneTopo,0x10008,"SysCustomizedFx_4"')
        capture = r'HKR,InterfaceSetting\SysRecCustomizedFx_4\FX\0,%PKEY_CompositeFX_EndpointEffectClsid%,%REG_MULTI_SZ%,%OEM_EFX%'
        numbered = numbered.replace('[Strings]', capture + '\n[Strings]')
        candidate = plan(numbered.encode(), HARDWARE)
        self.assertEqual(candidate['render_group'], 'SysCustomizedFx_4')
        self.assertEqual(candidate['render_topologies'], ['PrimaryLineOutTopo', 'FrontPanelHeadphoneTopo'])
        self.assertTrue(candidate['shared_render_group'])
        self.assertEqual(candidate['status'], 'REVIEW_ONLY_NOT_INSTALLABLE')
        self.assertNotIn('+' + capture, candidate['review_patch'])
        self.assertIn(r'SysCustomizedFx_4\FX\0', candidate['add_render_context_line'])
        with self.assertRaises(ValueError):
            plan(BASE.replace('SysCustomizedFx', 'SysCustomizedFx_4').encode(), HARDWARE)
        # Multiple reviewed output groups remain ambiguous.
        original = r'HKR,InterfaceSetting\SysCustomizedFx\FX\0,%PKEY_CompositeFX_EndpointEffectClsid%,%REG_MULTI_SZ%,%OEM_EFX%'
        with self.assertRaises(ValueError):
            plan(numbered.replace('[Strings]', original + '\n[Strings]').encode(), HARDWARE)

    def test_pnp_snapshot_superseded_extension(self):
        e = '{33333333-3333-3333-3333-333333333333}'
        rows = [
            {'file': 'oem1.inf', 'class': 'MEDIA', 'extension_id': None, 'driver_version': '01/01/2025,1.0.0.0'},
            {'file': 'oem2.inf', 'class': 'Extension', 'extension_id': e, 'driver_version': '01/01/2025,2.0.0.0'},
            {'file': 'oem3.inf', 'class': 'Extension', 'extension_id': e, 'driver_version': '01/01/2024,1.0.0.0'},
        ]
        header = f'Instance ID: {HARDWARE}&REV_1000\\INSTANCE\nDriver Name: oem1.inf\nExtension Driver Names: oem2.inf\nMatching Drivers:\n'
        blocks = []
        for name, ver, ext, status in [('oem1.inf','1.0.0.0',None,'Installed'),
                                        ('oem2.inf','2.0.0.0',e,'Installed / Extension'),
                                        ('oem3.inf','1.0.0.0',e,'Outranked / Extension')]:
            blocks.append(f'Driver Name: {name}\nDriver Version: 01/01/2025 {ver}\n' +
                          (f'Extension ID: {ext}\n' if ext else '') +
                          f'Matching Device ID: {HARDWARE}\nDriver Status: {status}\n')
        report = header + '\n'.join(blocks)
        eligible, excluded = reconcile_pnp_snapshot(rows, report, HARDWARE)
        self.assertEqual([row['file'] for row in eligible], ['oem1.inf','oem2.inf'])
        self.assertEqual(excluded, ['oem3.inf'])
        for altered in (report.replace('Outranked / Extension','Installed / Extension'),
                        report.replace('2.0.0.0','3.0.0.0'),
                        report.replace('Extension Driver Names: oem2.inf','Extension Driver Names: oem4.inf')):
            with self.assertRaises(ValueError):
                reconcile_pnp_snapshot(rows, altered, HARDWARE)
        with self.assertRaises(ValueError):
            reconcile_pnp_snapshot(rows[:1], report, HARDWARE)
        # All installed packages are present, but an outranked matching
        # package is missing. A partial backup is not a complete review.
        with self.assertRaisesRegex(ValueError, 'matching driver inventory differs'):
            reconcile_pnp_snapshot(rows[:2], report, HARDWARE)
        # The inverse mismatch must also be rejected.
        with self.assertRaisesRegex(ValueError, 'matching driver inventory differs'):
            reconcile_pnp_snapshot(rows, header + '\n'.join(blocks[:2]), HARDWARE)

    def test_duplicate_extension_id_stays_blocked(self):
        result = self.review([('other.inf', OTHER),
                              ('older.inf', OTHER + '\n; older package')])
        self.assertEqual(result['status'], 'BLOCKED_AMBIGUOUS')
        self.assertIsNone(result['candidate'])

    def test_conflicting_extension_is_blocked(self):
        result = self.review([('other.inf', OTHER + '\nHKR,FX, %PKEY_CompositeFX_EndpointEffectClsid%,0x10000,x')])
        self.assertEqual(result['status'], 'BLOCKED_AMBIGUOUS')
        self.assertIsNone(result['candidate'])

    def test_multiple_candidates_are_blocked(self):
        self.assertEqual(self.review([('second.inf', BASE)])['status'], 'BLOCKED_AMBIGUOUS')

    def test_duplicate_archive_names_are_blocked(self):
        with self.assertRaises(ValueError):
            self.review([('BASE.inf', OTHER)])

    def test_nonmatching_device_is_not_candidate(self):
        result = self.review([('other.inf', OTHER.replace(HARDWARE, HARDWARE+'9'))])
        self.assertEqual(len(result['matching_infs']), 1)


class LiveReview(unittest.TestCase):
    def test_binding_and_stale_reports(self):
        group = 'SysCustomizedFx_4'
        endpoint = '{0.0.0.00000000}.{11111111-1111-1111-1111-111111111111}'
        guid = '{22222222-2222-2222-2222-222222222222}'
        model = BASE.replace('SysCustomizedFx', group).replace(
            '[IntcAzAudModelAddReg]',
            f'[IntcAzAudModelAddReg]\nHKR,InterfaceSetting,SpeakerTopo,0x10008,"{group}"')
        extra = []
        strings = []
        for slot, key in ((13, 'Stream'), (14, 'Mode')):
            token = f'PKEY_CompositeFX_{key}EffectClsid'
            extra.append(rf'HKR,InterfaceSetting\{group}\FX\0,%{token}%,%REG_MULTI_SZ%,%OEM_EFX%')
            strings.append(f'{token}="{{d04e05a6-594b-4fb6-a80d-01af5eed7d1d}},{slot}"')
        raw = (model.replace('[Strings]', '\n'.join(extra) + '\n[Strings]') +
               '\n'.join(strings) + '\n').encode()
        digest = hashlib.sha256(raw).hexdigest()
        report = '\n'.join([f'Endpoint: {endpoint}', f'Hardware ID: {HARDWARE}',
                            r'Connected MEDIA interface (present/enabled, exact match): \\?\synthetic\SpeakerTopo',
                            'Legacy FX inventory complete: yes; native: no; other effects: yes',
                            *[f'FX slot {slot}: {guid}' for slot in (13, 14, 15)],
                            'Default active render endpoint revalidated after inspection.'])
        result = compare(raw, report, group, digest, endpoint, HARDWARE)
        self.assertTrue(all(result['ordered_slot_matches'].values()))
        self.assertFalse(result['installation_authorized'])
        self.assertEqual(result['equalizer_apo_slots'], [])
        footer = 'FX slot evidence and audio protection rechecked (read-only).'
        end = 'Default active render endpoint revalidated after inspection.'
        current = report.replace('FX slot 13:', '\n'.join((
            'FX slot 5: {EACD2258-FCAC-4FF4-B36D-419E924A6D79} (Equalizer APO class ID)',
            'FX slot 7: {EC1CC9CE-FAED-4822-828A-82A81A6F018F} (Equalizer APO class ID)',
            'FX slot 13:'))).replace(end, footer + '\n' + end)
        live = compare(raw, current.replace('\n', '\r\n'), group, digest, endpoint, HARDWARE)
        self.assertTrue(all(live['ordered_slot_matches'].values()))
        self.assertEqual(live['legacy_slots_present'], [5, 7])
        self.assertEqual(live['equalizer_apo_slots'], [5, 7])
        self.assertIn('legacy FX overlap; preserve current route', live['blockers'])
        self.assertFalse(live['installation_authorized'])
        for bad in (footer + ' extra', 'FX slot 7: bad', f'FX slot 12: {guid}',
                    footer + '\n' + footer, footer + f'\nFX slot 15: {guid}'):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                compare(raw, current.replace(footer, bad), group, digest, endpoint, HARDWARE)
        with self.assertRaisesRegex(ValueError, 'hardware ID missing or ambiguous'):
            compare(raw, report.replace('Hardware ID: ' + HARDWARE, 'Hardware ID: ' + HARDWARE + '9'),
                    group, digest, endpoint, HARDWARE)
        with self.assertRaisesRegex(ValueError, 'hardware ID missing or ambiguous'):
            compare(raw, report + '\nHardware ID: ' + HARDWARE, group, digest, endpoint, HARDWARE)
        with self.assertRaisesRegex(ValueError, 'exactly one matching model'):
            compare(raw, report, group, digest, endpoint, HARDWARE[:-1] + '9')
        with self.assertRaisesRegex(ValueError, 'different reviewed render group'):
            compare(raw, report, 'SysCustomizedFx', digest, endpoint, HARDWARE)
        with self.assertRaisesRegex(ValueError, 'digest differs'):
            compare(raw + b'\n', report, group, digest, endpoint, HARDWARE)
        with self.assertRaisesRegex(ValueError, 'ambiguous preflight endpoint'):
            compare(raw, report + '\nEndpoint: ' + endpoint, group, digest, endpoint, HARDWARE)
        with self.assertRaisesRegex(ValueError, 'ambiguous preflight endpoint'):
            compare(raw, report.replace(endpoint, endpoint.replace('1111', '3333')), group, digest, endpoint, HARDWARE)
        for invalid in (report + '\nDefault active render endpoint revalidated after inspection.',
                        report + '\nDefault endpoint changed. Discard this report and retry.',
                        report + '\nLegacy FX inventory complete: no; native: no; other effects: no'):
            with self.assertRaisesRegex(ValueError, 'incomplete or stale'):
                compare(raw, invalid, group, digest, endpoint, HARDWARE)


if __name__ == '__main__':
    unittest.main()

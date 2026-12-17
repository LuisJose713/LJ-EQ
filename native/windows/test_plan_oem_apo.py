"""Synthetic backup tests: no OEM files, device installation or signing."""
import tempfile
import unittest
import zipfile
from pathlib import Path
from plan_oem_apo import plan, review_backup
from test_oem_review_patch import ReviewPatchTests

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


if __name__ == '__main__':
    unittest.main()

import unittest
from oem_review_patch import extension_review_patch

BASE = '''[DeviceExtension_Install.Components]
AddComponent = RealtekAPO,,RealtekAPO_Install
[Other]
KEEP=1
[IntcAzAudModelAddReg]
  CHAIN=OEM1,OEM2 ; retain comment
[Strings]
OEM1=first
OEM2=second
'''
REVIEW = {'component_registration': ['[LJEQAPO_Install]', 'ComponentIDs = VEN_LJEQ&CID_LAB_APO'],
          'render_addreg_section': 'IntcAzAudModelAddReg',
          'replace_render_line': {'before': 'CHAIN=OEM1,OEM2', 'after': 'CHAIN=OEM1,OEM2,NATIVE'},
          'add_component_section': 'deviceextension_install.components',
          'add_component_line': 'AddComponent = LJEQAPO,,LJEQAPO_Install',
          'add_render_context_line': 'CONTEXT=CAPX', 'add_render_user_store_line': 'USER=CAPX',
          'add_render_volatile_store_line': 'VOLATILE=CAPX'}

class ReviewPatchTests(unittest.TestCase):
    def test_preserves_order_comments_and_oem_component(self):
        diff = extension_review_patch(BASE, REVIEW)
        self.assertIn('+  CHAIN=OEM1,OEM2,NATIVE ; retain comment', diff)
        self.assertIn('+CONTEXT=CAPX\n+USER=CAPX\n+VOLATILE=CAPX', diff)
        self.assertIn('+AddComponent = LJEQAPO,,LJEQAPO_Install', diff)
        self.assertIn('+[LJEQAPO_Install]', diff)
        self.assertEqual([line for line in diff.splitlines() if line.startswith('-') and not line.startswith('---')], ['-  CHAIN=OEM1,OEM2 ; retain comment'])

    def test_reject_duplicate_efx(self):
        with self.assertRaises(ValueError):
            extension_review_patch(BASE.replace('  CHAIN=OEM1,OEM2 ; retain comment', 'CHAIN=OEM1,OEM2\nCHAIN=OEM1,OEM2'), REVIEW)

    def test_reject_duplicate_component(self):
        with self.assertRaises(ValueError):
            extension_review_patch(BASE.replace('AddComponent = RealtekAPO,,RealtekAPO_Install', 'AddComponent = RealtekAPO,,RealtekAPO_Install\nAddComponent = RealtekAPO,,RealtekAPO_Install'), REVIEW)

    def test_reject_existing_registration(self):
        with self.assertRaises(ValueError):
            extension_review_patch(BASE+'\n[ljeqapo_install]\n', REVIEW)

    def test_reject_wrong_section(self):
        with self.assertRaises(ValueError):
            extension_review_patch(BASE.replace('[IntcAzAudModelAddReg]', '[Wrong]'), REVIEW)

    def test_crlf_same_review(self):
        self.assertEqual(extension_review_patch(BASE, REVIEW), extension_review_patch(BASE.replace('\n', '\r\n'), REVIEW))

if __name__ == '__main__':
    unittest.main()

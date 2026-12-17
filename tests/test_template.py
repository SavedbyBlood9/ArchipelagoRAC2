import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class TemplateTest(unittest.TestCase):
    def test_requires_the_apworlds_archipelago_version(self):
        # requires: version is the Archipelago version a generator needs, not the mod's version.
        manifest = json.loads((ROOT / 'apworld/rac2_openrac/archipelago.json').read_text(encoding='utf-8'))
        template = (ROOT / 'templates/ArchipelagoRAC2.yaml').read_text(encoding='utf-8')
        found = re.search(r'^requires:\s*\n\s+version:\s*([0-9.]+)', template, re.M)
        self.assertIsNotNone(found)
        self.assertEqual(found.group(1), manifest['minimum_ap_version'])


if __name__ == '__main__':
    unittest.main()

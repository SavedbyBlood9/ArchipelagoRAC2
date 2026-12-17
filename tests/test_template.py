import importlib.util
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


    def test_client_options_match_the_apworld(self):
        # src/session.cpp checks a seed's options against its own copy of native.py's table.
        spec = importlib.util.spec_from_file_location('native', ROOT / 'apworld/rac2_openrac/native.py')
        native = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(native)
        source = (ROOT / 'src/session.cpp').read_text(encoding='utf-8')
        rows = re.findall(r'\{"(\w+)", (-?\d+), (-?\d+), (-?\d+)\}', source)
        table = {key: (int(default), (int(lo), int(hi))) for key, default, lo, hi in rows}
        self.assertEqual(list(table), list(native.OPTION_KEYS))
        for key in native.OPTION_KEYS:
            self.assertEqual(table[key], (native.DEFAULTS[key], native.RANGES[key]), key)


if __name__ == '__main__':
    unittest.main()

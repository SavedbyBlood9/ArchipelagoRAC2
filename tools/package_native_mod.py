"""Package with the public SDK, preserving the original APRac2 MIT notice verbatim and mbedTLS's license."""
import argparse
import importlib.util
from pathlib import Path
import shutil
from zipfile import ZipFile

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--sdk',type=Path,required=True)
p.add_argument('--input',type=Path,required=True)
p.add_argument('--output',type=Path,required=True)
a=p.parse_args()
spec=importlib.util.spec_from_file_location('openrac_package_mod',a.sdk/'tools/package_mod.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
project=Path(__file__).resolve().parents[1]
shutil.copyfile(project/'CREDITS.md',a.input/'README-CREDITS.md')
shutil.copyfile(project/'development/README.md',a.input/'README.md')
upstream=project/'third_party/APRac2-LICENSE.md'
shutil.copyfile(upstream,a.input/'LICENSE.APRac2')
# mbedTLS (TLS for wss://) is linked into the client: its license goes with it.
shutil.copyfile(project/'third_party/mbedtls-LICENSE',a.input/'LICENSE.mbedtls')
packaged=module.package(a.input,a.output)
with ZipFile(packaged) as archive:
    if archive.read('LICENSE.APRac2')!=upstream.read_bytes():
        raise RuntimeError('Packaged APRac2 license differs from the original notice')
    if 'ui/tools/reward_models/generate.py' not in archive.namelist():
        raise RuntimeError('The package lacks the reward model generator (ui/tools/reward_models)')
# The archive keeps the SDK's name, <id>-<version>-<platform>.zip: the launcher and the OpenRAC
# mod index find a release's archives by it.
print(packaged)

"""Check the actual Windows installer before stopping a running application."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

import win32security


def verify_installer(path, version, plugin_version):
    path = Path(path).resolve(strict=True)
    descriptor = win32security.GetNamedSecurityInfo(
        str(path), win32security.SE_FILE_OBJECT, 0x10  # LABEL_SECURITY_INFORMATION
    )
    acl = descriptor.GetSecurityDescriptorSacl()
    for index in range(acl.GetAceCount() if acl else 0):
        header, _, sid = acl.GetAce(index)
        if header[0] == 0x11:  # SYSTEM_MANDATORY_LABEL_ACE_TYPE
            level = sid.GetSubAuthority(sid.GetSubAuthorityCount() - 1)
            if level < 0x2000:
                raise RuntimeError(f"Installer has a below-Medium Windows integrity label: {path}")

    with tempfile.TemporaryDirectory(prefix="151500px-menu-verify-") as scratch:
        receipt = Path(scratch) / "verified.json"
        subprocess.run(
            [str(path), "--operation", "verify", "--quiet", "--result-file", str(receipt)],
            check=True, timeout=60,
        )
        expected = {"ok": True, "version": version, "plugin_version": plugin_version}
        if json.loads(receipt.read_text("utf-8")) != expected:
            raise RuntimeError("Unexpected frozen installer verification receipt")
    print(f"Verified installer {version}, UXP {plugin_version}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installer", type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--uxp", required=True)
    args = parser.parse_args()
    verify_installer(args.installer, args.version, args.uxp)

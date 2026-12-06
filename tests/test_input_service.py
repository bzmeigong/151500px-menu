"""The retired TIP is removable, never selected or installed by the new backend."""
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from backend import input_service as service


class LegacyInputServiceTests(unittest.TestCase):
    def test_existing_registration_is_reported_separately_from_the_transport(self):
        with patch.object(service, '_read_hklm', return_value=None):
            self.assertFalse(service.status()['registered'])
        with patch.object(service, '_read_hklm', side_effect=lambda key, name='': 1 if name == 'Enable' else 'legacy'):
            status=service.status()
        self.assertTrue(status['registered'])
        self.assertEqual(status['channel'], 'injection')
        self.assertEqual(status['languages'], [0x0804, 0x0409])

    def test_install_cannot_elevate_or_create_registry_entries(self):
        with TemporaryDirectory() as folder, patch.object(service.ctypes.windll.shell32, 'ShellExecuteW') as elevate:
            with self.assertRaises(ValueError):
                service.request('install', folder)
            self.assertFalse(service.apply_privileged('install', Path(folder)/'result.json')['ok'])
            elevate.assert_not_called()

    def test_read_receipt_for_this_removal_only(self):
        with TemporaryDirectory() as folder:
            directory=Path(folder)
            previous=directory/'input-service-remove.json'
            previous.write_text('previous', encoding='utf-8')
            with patch.object(service.secrets, 'token_hex', return_value='c'*32):
                with patch.object(service.ctypes.windll.shell32, 'ShellExecuteW', return_value=5):
                    with self.assertRaisesRegex(RuntimeError, '管理员'):
                        service.request('remove', directory)
                def reply(*_):
                    (directory/('input-service-remove-'+'c'*32+'.json')).write_text('{"ok":true}', encoding='utf-8')
                    return 42
                with patch.object(service.ctypes.windll.shell32, 'ShellExecuteW', side_effect=reply):
                    self.assertTrue(service.request('remove', directory)['ok'])
                self.assertEqual(previous.read_text(), 'previous')

    def test_removal_requires_owned_keys_and_an_unchanged_install_manifest(self):
        with TemporaryDirectory() as folder:
            project=Path(folder)
            hashes={}
            for name in service.FILES:
                (project/name).write_bytes(name.encode())
                hashes[name]=hashlib.sha256(name.encode()).hexdigest()
            (project/service.PAYLOAD).write_text(json.dumps({'version':1,'clsid':service.CLSID,'files':hashes}), 'utf-8')
            keep=project/'user.txt'
            keep.write_text('keep',encoding='utf-8')
            with patch.object(service,'PROGRAM_DATA',project), patch.object(service,'_delete_tree') as erase:
                with patch.object(service,'_read_hklm',return_value='foreign'):
                    with self.assertRaises(ValueError):service._remove()
                erase.assert_not_called()
                with patch.object(service,'_read_hklm',return_value=None):
                    suspect=project/service.FILES[0]
                    suspect.write_bytes(b'foreign')
                    with self.assertRaises(ValueError):service._remove()
                    erase.assert_not_called()
                    self.assertEqual(suspect.read_bytes(), b'foreign')
                    suspect.write_bytes(suspect.name.encode())
                    result=service._remove()
                self.assertEqual(set(result['files']),set(service.FILES+(service.PAYLOAD,)))
                self.assertEqual({call.args[1] for call in erase.call_args_list},{service.TIP_KEY,service.CLASS_KEY})
                self.assertEqual(keep.read_text(),'keep')

import json
from pathlib import Path
import random
import sys
import tempfile
import unittest
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from profile_gripper import profile


class GripperProfileTests(unittest.TestCase):
    def setUp(self):
        self.path=Path(__file__).resolve().parents[1]/'cad/gripper_new/cad.json'

    def test_identifies_fingers_after_component_reordering(self):
        expected=profile(self.path)
        data=json.loads(self.path.read_text())
        random.Random(42).shuffle(data['bodies'])
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'cad.json';path.write_text(json.dumps(data))
            actual=profile(path)
        self.assertEqual(actual['pivots_yz_mm'],expected['pivots_yz_mm'])
        self.assertEqual(actual['tool_center_mm'],expected['tool_center_mm'])
        for role,index in actual['roles'].items():
            original_index=expected['roles'][role]
            self.assertEqual(data['bodies'][index]['id'],json.loads(self.path.read_text())['bodies'][original_index]['id'])

    def test_rejects_incomplete_gripper(self):
        data=json.loads(self.path.read_text());data['bodies'].pop()
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'cad.json';path.write_text(json.dumps(data))
            with self.assertRaises(ValueError):profile(path)

    def test_exported_meshes_match_selected_cad_bounds(self):
        root=self.path.parents[2]
        cad=json.loads(self.path.read_text())
        assembly=json.loads((root/'exports/assembly.json').read_text())
        selected=[body for body in assembly['bodies'] if body['source']=='gripper']
        self.assertEqual(len(selected),len(cad['bodies']))
        for body in selected:
            self.assertEqual(body['source_directory'],'gripper_new')
            mesh=json.loads((root/'exports'/body['mesh']).read_text())
            world=np.asarray(mesh['vertices'])
            source=(world-np.array(body['source_translation_m']))@np.array(body['source_rotation'])
            actual=np.array([source.min(axis=0),source.max(axis=0)])
            expected=np.array(cad['bodies'][body['source_index']]['bounds_m'])
            np.testing.assert_allclose(actual,expected,atol=1e-7)


if __name__=='__main__':unittest.main()

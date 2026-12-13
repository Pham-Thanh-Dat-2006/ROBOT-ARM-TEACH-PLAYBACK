import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from model import Trajectory, validate


class ModelTests(unittest.TestCase):
    def setUp(self):
        self.assembly = {'units': 'm', 'bodies': [{'id': 'a'}, {'id': 'b'}]}
        self.rig = {'reviewed': True, 'up_axis': 'Z', 'base': 'base', 'links': [
            {'name': 'base', 'origin_m': [0, 0, 0], 'mass_kg': 1, 'bodies': ['a']},
            {'name': 'arm', 'origin_m': [0, 0, 1], 'mass_kg': 1, 'bodies': ['b']}],
            'joints': [{'name': 'hinge', 'parent': 'base', 'child': 'arm', 'type': 'revolute',
                        'pivot_m': [0, 0, 1], 'axis_world': [0, 1, 0], 'lower': -1,
                        'upper': 1, 'stiffness': 10, 'damping': 1, 'max_force': 1}]}

    def test_tree_and_coverage(self):
        validate(self.rig, self.assembly)
        for mutate in [lambda r: r['links'][1]['bodies'].append('a'),
                       lambda r: r['joints'].clear(),
                       lambda r: r['joints'][0].update(child='base'),
                       lambda r: r['joints'][0].update(axis_world=[0, 0, 0]),
                       lambda r: r.update(reviewed=False)]:
            rig = copy.deepcopy(self.rig)
            mutate(rig)
            with self.assertRaises(ValueError):
                validate(rig, self.assembly)

    def test_interpolation_and_format(self):
        track = Trajectory(['arm', 'finger'])
        track.append(0, [0, 0.01])
        track.append(2, [1, 0.03])
        self.assertEqual(track.at(-1), [0, 0.01])
        self.assertAlmostEqual(track.at(1)[0], 0.5)
        self.assertAlmostEqual(track.at(1)[1], 0.02)
        self.assertEqual(track.at(3), [1, 0.03])
        loaded = Trajectory.from_dict(track.to_dict(), ['arm', 'finger'])
        self.assertEqual(loaded.samples, track.samples)
        with self.assertRaises(ValueError):
            Trajectory.from_dict(track.to_dict(), ['finger', 'arm'])
        with self.assertRaises(ValueError):
            track.append(2, [0, 0])
        with self.assertRaises(ValueError):
            track.append(3, [float('nan'), 0])


if __name__ == '__main__':
    unittest.main()

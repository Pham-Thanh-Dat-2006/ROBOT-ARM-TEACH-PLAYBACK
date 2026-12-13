"""Validation shared by the USD builder and offline checks."""
import math
import re


def vector(value):
    return isinstance(value, list) and len(value) == 3 and all(
        isinstance(x, (float, int)) and math.isfinite(x) for x in value)


def validate(rig, assembly):
    if rig.get('reviewed') is not True:
        raise ValueError('CAD joint frames, limits and rigid groups have not been reviewed.')
    if rig.get('up_axis') != 'Z' or assembly.get('units') != 'm':
        raise ValueError('Export a Z-up assembly in meters; rotate the assembly in Fusion first.')
    links = rig['links']
    names = [link['name'] for link in links]
    joints = rig['joints']
    joint_names = [joint['name'] for joint in joints]
    if not links or len(set(names)) != len(names) or len(set(joint_names)) != len(joint_names):
        raise ValueError('Empty links or duplicate link/joint names.')
    if not all(re.fullmatch('[A-Za-z_][A-Za-z0-9_]*', name) for name in names + joint_names):
        raise ValueError('Use simple USD identifiers for link and joint names.')
    if rig['base'] not in names:
        raise ValueError('Missing base link.')
    assigned = []
    for link in links:
        if not vector(link.get('origin_m')) or not isinstance(link.get('mass_kg'), (int, float)):
            raise ValueError('Missing measured link origin/mass: ' + link['name'])
        if not math.isfinite(link['mass_kg']) or link['mass_kg'] <= 0 or not link['bodies']:
            raise ValueError('Each link needs geometry and a positive mass.')
        assigned.extend(link['bodies'])
    expected = [body['id'] for body in assembly['bodies']]
    if len(assigned) != len(set(assigned)) or set(assigned) != set(expected):
        raise ValueError('Assign every exported body to exactly one rigid link.')
    parents = {}
    for joint in joints:
        if joint['parent'] not in names or joint['child'] not in names:
            raise ValueError('Unknown joint endpoint.')
        if joint['child'] in parents or joint['child'] == rig['base']:
            raise ValueError('Closed loop or multiple parents: requires a separate constraint model.')
        parents[joint['child']] = joint['parent']
        if not vector(joint.get('pivot_m')) or not vector(joint.get('axis_world')):
            raise ValueError('Missing measured pivot/axis: ' + joint['name'])
        if abs(sum(x*x for x in joint['axis_world']) - 1) > 1e-5:
            raise ValueError('Joint axis must be a unit vector.')
        if joint['type'] not in ('fixed', 'revolute', 'prismatic'):
            raise ValueError('Unsupported joint type.')
        if joint['type'] != 'fixed':
            for key in ('lower', 'upper', 'stiffness', 'damping', 'max_force'):
                value = joint.get(key)
                if not isinstance(value, (float, int)) or not math.isfinite(value):
                    raise ValueError('Missing finite ' + key + ': ' + joint['name'])
            if not joint['lower'] <= 0 <= joint['upper'] or joint['lower'] >= joint['upper']:
                raise ValueError('Joint limits must contain the exported zero pose.')
            if joint['stiffness'] <= 0 or joint['damping'] < 0 or joint['max_force'] <= 0:
                raise ValueError('Invalid drive gains or force limit.')
    for name in names:
        seen = set()
        current = name
        while current != rig['base']:
            if current in seen or current not in parents:
                raise ValueError('Disconnected/cyclic link: ' + name)
            seen.add(current)
            current = parents[current]
    for joint in rig.get('loop_joints', []):
        if joint['parent'] not in names or joint['child'] not in names:
            raise ValueError('Unknown closed-loop endpoint.')
        if not vector(joint.get('pivot_m')) or not vector(joint.get('axis_world')):
            raise ValueError('Missing loop pivot or axis.')


class Trajectory:
    def __init__(self, names):
        self.names = list(names)
        self.samples = []

    def append(self, time, positions):
        values = list(map(float, positions))
        if len(values) != len(self.names) or not all(math.isfinite(v) for v in values):
            raise ValueError('Invalid joint positions.')
        if not math.isfinite(time) or time < 0 or (self.samples and time <= self.samples[-1][0]):
            raise ValueError('Sample times must increase.')
        self.samples.append((float(time), values))

    def at(self, time):
        from bisect import bisect_right
        if not self.samples:
            raise ValueError('No recorded samples.')
        index = bisect_right(self.samples, time, key=lambda sample: sample[0])
        if index == 0:
            return self.samples[0][1][:]
        if index == len(self.samples):
            return self.samples[-1][1][:]
        t0, q0 = self.samples[index-1]
        t1, q1 = self.samples[index]
        alpha = (time-t0)/(t1-t0)
        return [a + alpha*(b-a) for a, b in zip(q0, q1)]

    def to_dict(self):
        return {'version': 1, 'joint_names': self.names, 'units': 'rad_or_m', 'samples': self.samples}

    @classmethod
    def from_dict(cls, data, names):
        if data.get('version') != 1 or data.get('joint_names') != list(names) or data.get('units') != 'rad_or_m':
            raise ValueError('Recording format or joint order does not match this robot.')
        result = cls(names)
        for time, positions in data['samples']:
            result.append(time, positions)
        if len(result.samples) < 2:
            raise ValueError('Record at least two samples.')
        return result

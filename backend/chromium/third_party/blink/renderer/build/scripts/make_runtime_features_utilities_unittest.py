# Copyright 2019 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.

import unittest

import make_runtime_features_utilities as util
from blinkbuild.name_style_converter import NameStyleConverter


def _feature(name,
             depends_on=[],
             implied_by=[],
             origin_trial_feature_name=None):
    return {
        'name': name,
        'depends_on': depends_on,
        'implied_by': implied_by,
        'origin_trial_feature_name': origin_trial_feature_name
    }


class MakeRuntimeFeaturesUtilitiesTest(unittest.TestCase):
    def test_cycle(self):
        # Cycle: 'c' => 'd' => 'e' => 'c'
        with self.assertRaisesRegex(
                AssertionError, 'Cycle found in depends_on/implied_by graph'):
            util.origin_trials([
                _feature('a', depends_on=['b']),
                _feature('b'),
                _feature('c', implied_by=['a', 'd']),
                _feature('d', depends_on=['e']),
                _feature('e', implied_by=['c'])
            ])

    def test_bad_dependency(self):
        with self.assertRaisesRegex(AssertionError,
                                     'a: Depends on non-existent-feature: x'):
            util.origin_trials([_feature('a', depends_on=['x'])])

    def test_bad_implication(self):
        with self.assertRaisesRegex(AssertionError,
                                     'a: Implied by non-existent-feature: x'):
            util.origin_trials([_feature('a', implied_by=['x'])])
        with self.assertRaisesRegex(
                AssertionError,
                'a: A feature must be in origin trial if implied by an origin trial feature: b'
        ):
            util.origin_trials([
                _feature('a', implied_by=['b']),
                _feature('b', origin_trial_feature_name='b')
            ])

    def test_both_dependency_and_implication(self):
        with self.assertRaisesRegex(
                AssertionError,
                'c: Only one of implied_by and depends_on is allowed'):
            util.origin_trials([
                _feature('a'),
                _feature('b'),
                _feature('c', depends_on=['a'], implied_by=['b'])
            ])

    def test_origin_trials(self):
        features = [
            _feature(NameStyleConverter('a')),
            _feature(
                NameStyleConverter('b'),
                depends_on=['a'],
                origin_trial_feature_name='b'),
            _feature(NameStyleConverter('c'), depends_on=['b']),
            _feature(NameStyleConverter('d'), depends_on=['b']),
            _feature(NameStyleConverter('e'), depends_on=['d'])
        ]
        self.assertSetEqual(util.origin_trials(features), {'b', 'c', 'd', 'e'})

        features = [
            _feature('a'),
            _feature('b', depends_on=['x', 'y']),
            _feature('c', depends_on=['y', 'z']),
            _feature('x', depends_on=['a']),
            _feature('y', depends_on=['x'], origin_trial_feature_name='y'),
            _feature('z', depends_on=['y'])
        ]
        self.assertSetEqual(util.origin_trials(features), {'b', 'c', 'y', 'z'})

    def test_fixed_features(self):
        def feature(name, status, **kwargs):
            return {'name': name, 'status': status, **kwargs}

        features = [
            feature('on', 'stable'),
            feature('off', 'test'),
            feature('experimental', 'experimental'),
            feature('no_status', None),
            feature('mac_only', {'Mac': 'stable', 'default': 'test'}),
            feature('not_android', {'Android': 'test', 'default': 'stable'}),
            # Something may change these.
            feature('switchable', 'stable', switchable=True),
            feature('public', 'stable', public=True),
            feature('browser', 'stable', browser_process_read_access=True),
            feature('trial', 'stable', origin_trial_feature_name='trial'),
            feature('own_base_feature', 'stable', base_feature='Other'),
            # Dependencies and implications count.
            feature('needs_on', 'stable', depends_on=['on']),
            feature('needs_off', 'stable', depends_on=['off']),
            feature('needs_switchable', 'stable', depends_on=['switchable']),
            feature('needs_trial', 'test', depends_on=['trial']),
            feature('implied_by_off', 'test', implied_by=['off']),
            feature('implied_by_public', 'test', implied_by=['public']),
        ]
        self.assertDictEqual(
            util.fixed_features(features), {
                'on': True,
                'off': False,
                'not_android': True,
                'needs_on': True,
                'needs_off': False,
                'implied_by_off': False,
            })


if __name__ == "__main__":
    unittest.main()

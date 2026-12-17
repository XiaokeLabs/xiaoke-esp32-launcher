"""Release logging may shrink, but the frozen factory reserve may not."""
from pathlib import Path
import sys
import unittest
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from build_board import fit_factory_image


class FactoryBudgetTests(unittest.TestCase):
    options = ('CONFIG_LOG_DEFAULT_LEVEL_ERROR=y\nCONFIG_LOG_DYNAMIC_LEVEL_CONTROL=n\n'
               'CONFIG_LOG_MAXIMUM_EQUALS_DEFAULT=y\nCONFIG_ESP_ERR_TO_NAME_LOOKUP=n\n'
               'CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL=y\n')

    def test_exact_fit_keeps_existing_options(self):
        build = Mock(return_value=768)
        fit_factory_image(build, self.options, 896, 128, False)
        build.assert_called_once_with(self.options)

    def test_only_diagnostic_settings_change_on_retry(self):
        build = Mock(side_effect=[769, 768])
        fit_factory_image(build, self.options, 896, 128, False)
        self.assertEqual(build.call_count, 2)
        quiet = build.call_args.args[0]
        self.assertIn('CONFIG_LOG_DEFAULT_LEVEL_NONE=y', quiet)
        for key in ('LOG_DEFAULT_LEVEL_', 'LOG_DYNAMIC_LEVEL_CONTROL=', 'LOG_MAXIMUM_EQUALS_DEFAULT=',
                    'ESP_ERR_TO_NAME_LOOKUP='):
            self.assertEqual(quiet.count('CONFIG_' + key), 1)
        self.assertIn('CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL=y', quiet)

    def test_reserve_is_mandatory_after_retry(self):
        build = Mock(side_effect=[880, 769, 769])
        with self.assertRaisesRegex(ValueError, 'growth reserve'):
            fit_factory_image(build, self.options, 896, 128, False)
        self.assertEqual(build.call_count, 3)

    def test_lto_retry_preserves_options_and_exact_reserve(self):
        build = Mock(side_effect=[880, 769, 768])
        fit_factory_image(build, self.options, 896, 128, False)
        self.assertEqual(build.call_args_list[1].args, build.call_args.args)
        self.assertEqual(build.call_args.kwargs, {'factory_lto': True})

    def test_no_silent_lab_build_or_retry_on_compiler_error(self):
        for lab, reserve in [(True, 128), (False, 0)]:
            build = Mock(return_value=897)
            with self.assertRaises(ValueError):
                fit_factory_image(build, self.options, 896, reserve, lab)
            build.assert_called_once_with(self.options)
        build = Mock(side_effect=RuntimeError('SDK build failed'))
        with self.assertRaises(RuntimeError):
            fit_factory_image(build, self.options, 896, 128, False)
        build.assert_called_once_with(self.options)

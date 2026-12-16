#!/usr/bin/env python3

#                               POK header
#
# The following file is a part of the POK project. Any modification should
# be made according to the POK licence. You CANNOT use this file or a part
# of a file for your own project.
#
# For more information on the POK licence, please see our LICENCE FILE
#
# Please follow the coding guidelines described in doc/CODING_GUIDELINES
#
#                                      Copyright (c) 2026 POK team

"""Check the exit status of the generators' --test mode."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


GENERATORS = ("gen_dependencies", "gen_deployment")

# Append an independent doctest so edits to existing examples don't affect
# the failure case.
FAILING_DOCTEST = '''


def intentional_failure():
    """
    >>> 1 + 1
    3
    """
'''


class GeneratorDoctestTest(unittest.TestCase):
    def run_doctests(self, script):
        return subprocess.run([sys.executable, script, "--test"],
                              capture_output=True, text=True, check=False)

    def test_passing_doctests_exit_zero(self):
        for name in GENERATORS:
            with self.subTest(generator=name):
                result = self.run_doctests(Path(__file__).with_name(name))
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_failing_doctest_exits_nonzero(self):
        for name in GENERATORS:
            with self.subTest(generator=name), tempfile.TemporaryDirectory() as tmp:
                source = Path(__file__).with_name(name).read_text(encoding="utf-8")
                script = Path(tmp) / name
                # Put the doctest before the script's entry point so it's discovered.
                body, entrypoint = source.rsplit("if __name__ == '__main__':", 1)
                script.write_text(body.rstrip() + FAILING_DOCTEST +
                                  "\n\nif __name__ == '__main__':" + entrypoint,
                                  encoding="utf-8")
                result = self.run_doctests(script)
                self.assertIn("intentional_failure", result.stdout, result.stdout + result.stderr)
                self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()

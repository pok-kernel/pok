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

#!/usr/bin/env python3

import subprocess
import sys

expected = """Step 0
Received value 1
Computed value 0
Step 1
Received value 2
Skipping computation: zero divisor
Step 2
Received value 3
Computed value 3
"""
actual = subprocess.check_output([sys.argv[1]], text=True)
if actual != expected:
    sys.exit(f"Expected:\n{expected}\nGot:\n{actual}")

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
#                                      Copyright (c) 2007-2026 POK team

# Copyright (c) 2026 POK team
"""Compile one binder-free partition unit without colliding .o/.ali names."""
import pathlib
import shutil
import subprocess
import sys
import tempfile

source, output = (pathlib.Path(p).resolve() for p in sys.argv[1:3])
with tempfile.TemporaryDirectory(dir=output.parent) as work:
    obj = pathlib.Path(work) / source.with_suffix(".o").name
    subprocess.run([*sys.argv[3:], str(source), "-o", str(obj)], cwd=work, check=True)
    shutil.copyfile(obj, output)

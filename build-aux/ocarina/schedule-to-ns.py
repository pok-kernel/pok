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

#!/usr/bin/env python3
"""Convert the pinned backend's millisecond schedule macros to nanoseconds."""
import re
import sys
from pathlib import Path

path = Path(sys.argv[1])
text = path.read_text()
for name, pattern in (
    ("SLOTS", r"\{\d+(?:,\s*\d+)*\}"),
    ("MAJOR_FRAME", r"\d+"),
):
    text, count = re.subn(
        rf"^(#define POK_CONFIG_SCHEDULING_{name} )({pattern})$",
        lambda m: m[1] + re.sub(r"\d+", lambda n: str(int(n[0]) * 1_000_000), m[2]),
        text,
        flags=re.MULTILINE,
    )
    if count != 1:
        sys.exit(f"Unexpected Ocarina schedule: {name}")
path.write_text(text)

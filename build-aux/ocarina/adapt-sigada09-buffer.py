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

"""Handle the full and empty results of SIGAda09's nonblocking buffer polls."""

import sys
from pathlib import Path

path = Path(sys.argv[1])
code = path.read_text()
send = "    ASSERT_RET(ret);"
receive = "    sigada09__queued_buffer_consumer_spg (consumed_data_dvalue);"
poll = "    RECEIVE_BUFFER (consumed_data_id, 0,"
if code.count(send) != 2 or code.count(poll) != 1 or code.count(receive) != 1:
    sys.exit("Unexpected generated SIGAda09 buffer activity")
code = code.replace(send, "    ASSERT_RET_WITH_EXCEPTION(ret, POK_ERRNO_FULL);")
code = code.replace(receive, "    if (ret == POK_ERRNO_OK)\n  " + receive)
path.write_text(code)

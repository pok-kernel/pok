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

"""Repair missing transfers and empty-read handling in Ocarina 2021.1."""
import re
import sys
from pathlib import Path

root = Path(sys.argv[1])
sender, receiver = sys.argv[2:4]
mils = sender == "sender_processor"

tx, = (root / sender).glob("*_netif/activity.c")
text = tx.read_text()
reads = re.findall(r"^    ret = pok_port_sampling_read .*&\((\w+)_valid\)\);$", text, re.M)
if not reads:
    sys.exit(f"No generated transmit ports in {tx}")
for port in reads:
    text, count = re.subn(
        rf"(^    ret = pok_port_sampling_read .*&\({port}_valid\)\);\n)"
        r"    ASSERT_RET_WITH_EXCEPTION\(ret, POK_ERRNO_EMPTY\);",
        rf"\1"
        f"    {port}_valid = ret == POK_ERRNO_OK && {port}_valid && "
        f"{port}_length == sizeof ({port}_dvalue);",
        text,
        flags=re.M,
    )
    if count != 1:
        sys.exit(f"Unexpected sampling read in {tx}")
    text, count = re.subn(
        rf"^    (rtl8029_write .* {port}_length\);)$",
        rf"    if ({port}_valid)\n      \1",
        text,
        flags=re.M,
    )
    if count != 1:
        sys.exit(f"Unexpected transmit code in {tx}")
tx.write_text(text)

rx, = (root / receiver).glob("*_netif/activity.c")
text = rx.read_text()
text, count = re.subn(
    r"    rtl8029_read \((\w+)_incoming(\w*)_id, &\(\1_incoming\2_dvalue\), sizeof \((?:int|pok_protocols_blowfish_data_t|pok_protocols_des_data_t)\)\);",
    r"    if (rtl8029_read (\1_incoming\2_id, &\1_incoming\2_dvalue, sizeof (\1_incoming\2_dvalue)) == POK_ERRNO_OK)\n"
    r"      pok_port_sampling_write (\1_outgoing\2_id, &\1_incoming\2_dvalue, sizeof (\1_incoming\2_dvalue));",
    text,
)
if count != len(reads):
    sys.exit(f"Unexpected receive code in {rx}")
# Ocarina declares the output IDs in main.c but fails to reference them here.
ids = "".join(f"extern uint8_t {p}_id;\n" for p in re.findall(r"pok_port_sampling_write \((\w+)_id,", text))
rx.write_text("#include <errno.h>\n#include <middleware/port.h>\n" + ("#include <protocols/protocols.h>\n" if mils else "") + text.replace("#include <types.h>\n", "#include <types.h>\n" + ids, 1))

for app in (root / receiver).glob("*/activity.c"):
    if app == rx:
        continue
    text = app.read_text()
    text, count = re.subn(
        r"(^    ret = pok_port_sampling_read \(\w+, &\((\w+)\), "
        r"&\((\w+)\), &\((\w+)_valid\)\);\n)"
        r"    ASSERT_RET_WITH_EXCEPTION\(ret, POK_ERRNO_EMPTY\);",
        r"\1    if (ret != POK_ERRNO_OK || !\4_valid || \3 != sizeof (\2)) {\n"
        r"      pok_thread_period ();\n      continue;\n    }",
        text,
        flags=re.M,
    )
    if count == 0:
        text, count = re.subn(
            r"(^    ret = pok_port_queueing_receive .*&\((\w+)_length\)\);\n)"
            r"    ASSERT_RET_WITH_EXCEPTION\(ret, POK_ERRNO_EMPTY\);",
            r"\1    if (ret != POK_ERRNO_OK || \2_length != sizeof (\2_dvalue)) {\n"
            r"      pok_thread_period ();\n      continue;\n    }",
            text,
            flags=re.M,
        )
    expected = 2 if mils and app.parent.name.endswith("_topsecretandsecret") else 1
    if count != expected:
        sys.exit(f"Unexpected application receiver in {app}")
    if expected == 2:
        # Blowfish operates on one full block, not a 32-bit AADL Integer.
        name = "receiver_partition_topsecretandsecret_valueone_dvalue"
        old = f"  types__integer {name};"
        if text.count(old) != 1:
            sys.exit(f"Unexpected MILS Blowfish destination in {app}")
        text = text.replace(old, f"  uint64_t {name};")
    app.write_text(text)

if mils:
    app = root / sender / "sender_partition_topsecret/activity.c"
    text = app.read_text()
    name = "sender_partition_topsecret_valueout_dvalue"
    old = f"    pok_protocols_blowfish_marshall (&({name}),"
    if text.count(old) != 1:
        sys.exit(f"Unexpected MILS Blowfish source in {app}")
    app.write_text(text.replace(old,
        f"    uint64_t block = (uint32_t){name};\n"
        "    pok_protocols_blowfish_marshall (&block,"))


for main in [tx.with_name("main.c"), *(root / receiver).glob("*/main.c")]:
    text = main.read_text()
    text, count = re.subn(
        r"(pok_port_sampling_create .*POK_PORT_DIRECTION_IN, )0,",
        r"\g<1>pok_time_milliseconds (4000),",
        text,
    )
    if count:
        main.write_text(text)

for node in (sender, receiver):
    deployment = root / node / "kernel/deployment.c"
    text = deployment.read_text()
    names = re.search(r"pok_ports_names\[.*\] = \{([^}]+)\};", text)
    if not names:
        sys.exit(f"Missing generated port names in {deployment}")
    length = max(map(len, re.findall(r'"([^"]+)"', names[1])))
    deployment.write_text(text + f"\nuint32_t pok_ports_names_max_len = {length};\n")

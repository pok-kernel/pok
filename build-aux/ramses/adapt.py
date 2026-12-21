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

"""Adapt the pinned RAMSES POK backend output for the two-partition test."""

import re
import sys
from pathlib import Path


def replace(text, pattern, replacement):
    text, count = re.subn(pattern, replacement, text, flags=re.MULTILINE)
    if count != 1:
        raise ValueError(f"Unexpected RAMSES output: {pattern!r} matched {count} times")
    return text


def adapt(root):
    cpu = root / 'ws/queue/output/generated-code/pok/cpu'
    kernel = cpu / 'kernel'
    deployment = kernel / 'deployment.h'
    text = deployment.read_text()
    # Routing arrays use pr1/pr2 order. The generator assigns partition IDs
    # in the opposite order; pack pr1 first and remap the schedule/budgets.
    for name, old, new in [
        ('PARTITIONS_NLOCKOBJECTS', r'\{5,3\}', '{3,5}'),
        ('SCHEDULING_SLOTS_ALLOCATION', r'\{0,1\}', '{1,0}'),
        ('NB_THREADS', '10', '14'),
        ('PARTITIONS_NTHREADS', r'\{3,3\}', '{5,5}'),
        ('PARTITIONS_SIZE', r'\{80000,80000\}', '{2097152,2097152}'),
        ('STACKS_SIZE', '400040', '2200000'),
    ]:
        key = f'#define POK_CONFIG_{name} '
        text = replace(text, f'^{key}{old}$', key + new)
    # This test covers queuing, not generated health monitoring.
    text = replace(text, r'^#define POK_USE_GENERATED_PARTITION_ERROR_HANDLER 1\n', '')
    deployment.write_text(text + '\n#define POK_NEEDS_SHUTDOWN 1\n')
    routing = kernel / 'routing.h'
    routing.write_text(replace(routing.read_text(),
        r'^(#define POK_CONFIG_PARTITIONS_PORTS )\{1,0,\}$', r'\g<1>{0,1,}'))
    # The generated dispatch loop polls partition ports. The old generic
    # receive wrapper treated INFINITE_TIME_VALUE as a poll by accident;
    # explicitly request a poll now that framed APEX queues honor the timeout.
    runtime = root / 'runtime/arinc653/c_src/aadl_ports_standard_arinc653.c'
    text = runtime.read_text()
    for call in ('SEND_QUEUING_MESSAGE', 'RECEIVE_QUEUING_MESSAGE'):
        pattern = rf'({call}\(\*queuing_port,\s*)' + (
            r'((?:[^;]*?,\s*){2})INFINITE_TIME_VALUE' if call.startswith('SEND')
            else r'()INFINITE_TIME_VALUE'
        )
        text = replace(text, pattern, r'\g<1>\g<2>0')
    runtime.write_text(text)
    # The generated startup worker omitted STACK_SIZE, and the runtime
    # requests a 1 MB stack. Reference POK uses fixed 8 KiB stack slots.
    dispatch = root / 'runtime/arinc653/c_src/aadl_dispatch_arinc653.c'
    dispatch.write_text(replace(dispatch.read_text(),
        r'tattr\.STACK_SIZE = 1000000;', 'tattr.STACK_SIZE = 8192;'))
    for part in ('pr1', 'pr2'):
        header = cpu / part / 'main.h'
        text = replace(header.read_text(), r'^#define POK_CONFIG_STACKS_SIZE \d+$',
                       '#define POK_CONFIG_STACKS_SIZE 1100000')
        header.write_text(text + '\n#define POK_NEEDS_SHUTDOWN 1\n')
        defines = re.findall(r'^#define POK_.*$', text, re.MULTILINE)
        (cpu / part / 'pok-config.h').write_text('\n'.join(defines) + '\n#define POK_NEEDS_SHUTDOWN 1\n')
        main = cpu / part / 'main.c'
        text = replace(main.read_text(), r'^  pok_error_handler_create\(\);\n', '')
        main.write_text(replace(text, r'^  tattr\.BASE_PRIORITY = MAX_PRIORITY_VALUE;$',
            '  tattr.BASE_PRIORITY = MAX_PRIORITY_VALUE;\n  tattr.STACK_SIZE = 8192;'))


if __name__ == '__main__':
    adapt(Path(sys.argv[1]))

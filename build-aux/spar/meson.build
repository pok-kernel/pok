spar_example = get_option('spar_example')
smoke = {'data-arrays': 'DATA_ARRAYS', 'arinc653-queueing': 'QUEUEING', 'arinc653-sampling': 'SAMPLING',
  'arinc653-buffer': 'LOCAL_IPC', 'arinc653-blackboard': 'LOCAL_IPC', 'arinc653-events': 'EVENTS',
  'partitions-threads': 'PARTITIONS_THREADS', 'exceptions-handled': 'EXCEPTIONS'}
is_ramses_model = spar_example == 'ramses-queueing'
local_example = spar_example in ['arinc653-buffer', 'arinc653-blackboard', 'arinc653-events', 'partitions-threads']
source_dir = meson.project_source_root() / 'examples' / spar_example
payloads = {'pr1': [source_dir / 'send.c'], 'pr2': [source_dir / 'receive.c']}
if is_ramses_model
  payloads = {'pr1': ['../ramses/payload.c'], 'pr2': ['../ramses/payload.c']}
elif spar_example == 'partitions-threads'
  payloads = {'part1': [source_dir / 'hello1.c', source_dir / 'threadstart.c'], 'part2': [source_dir / 'hello2.c']}
elif spar_example == 'arinc653-events'
  payloads = {'part1': [source_dir / 'ocarina/callbacks.c']}
elif local_example
  payloads = {'part1': [source_dir / 'send.c', source_dir / 'receive.c']}
endif
partitions = []
foreach name, payload : payloads
  part = spar_output / name
  args = compile_args + ['-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1', '-include', part / 'config.h']
  if spar_example == 'arinc653-sampling' and name == 'pr2'
    args += ['-DPOK_NEEDS_ARINC653_SAMPLING=1', '-DPOK_SPAR_APEX_SAMPLING_STATUS_TEST=1']
  endif
  lib = static_library(scenario + '-' + name + '-pok', libpok_c,
    include_directories: libpok_includes, c_args: args)
  smoke_args = is_ramses_model ? [] : ['-DPOK_' + smoke[spar_example] + '_SMOKE_TEST=1']
  generated = files(part / 'main.c')
  if not local_example
    generated += files(part / 'subprograms.c')
  endif
  wrapping = spar_example == 'exceptions-handled' and name == 'pr2' ? ['-Wl,--wrap=main'] : []
  partitions += executable(scenario + '-' + name + '.elf', generated, files(payload),
    include_directories: libpok_includes,
    c_args: args + ['-I' + part] + smoke_args,
    link_with: lib,
    link_args: link_args + wrapping + ['-T', (meson.project_source_root() / 'misc/ldscripts/x86/x86-qemu/partition.lds')],
    link_depends: partition_lds)
endforeach
kernel_header = files(spar_output / 'kernel.h')
asm_header = files('../../kernel/include/core/processor-count.h')
asm_args = ['-include', meson.project_source_root() / 'kernel/include/core/processor-count.h']
kernel_args = ['-include', spar_output / 'kernel.h', '-DPOK_NEEDS_SHUTDOWN=1', '-DPOK_NEEDS_DEBUG=1'] + asm_args
if meson.get_compiler('c').has_argument('-Wno-unused-but-set-variable')
  kernel_args += ['-Wno-unused-but-set-variable']
endif
if spar_example == 'arinc653-sampling'
  # Exercise the legacy generator flag used by the checked-in Ada example.
  kernel_args += ['-DPOK_GENERATED_CODE=1']
endif
if not local_example
  extra_kernel = files(spar_output / 'routing.c')
endif
if is_ramses_model
  expected = files('../ramses/expected.txt')
  receiver_filter = ['Receive value ']
else
  expected = files('../ocarina' / (spar_example + '-expected.txt'))
  receiver_filter = [spar_example == 'data-arrays' ? 'Received value: ' : '[smoke] ']
endif

cpu = ocarina_output / 'generated-code/cpu'
example = meson.project_source_root() / 'examples' / ocarina_example
base = compile_args + ['-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1']
partitions = []
extra_kernel = []
if ocarina_distributed
  sender = get_option('ocarina_node') == 'sender'
  callback = sender ? 'send.c' : 'receive.c'
  if ocarina_example == 'network'
    node = sender ? 'node1' : 'node2'
    partition_sources = {
      node + '_partition_secret': [callback],
      node + '_partition_topsecret': [callback],
      node + '_partition_unclassified': [callback],
      node + '_netif': [],
    }
  elif ocarina_example == 'case-study-mils'
    role = get_option('ocarina_node')
    node = role + '_processor'
    partition_sources = sender ? {
      'sender_partition_secret': ['usercode.c'],
      'sender_partition_topsecret': ['usercode.c'],
      'sender_partition_unclassified': ['usercode.c'],
      'sender_netif': [],
    } : {
      'receiver_partition_topsecretandsecret': ['usercode.c'],
      'receiver_partition_unclassified': ['usercode.c'],
      'receiver_netif': [],
    }
  else
    role = get_option('ocarina_node')
    node = role + '_cpu'
    example = meson.project_source_root() / 'examples/case-study-osadl11'
    partition_sources = {role: [callback], role + '_netif': []}
  endif
  cpu = ocarina_output / 'generated-code' / node
  smoke_flag = []
elif ocarina_example == 'case-study-sigada09'
  cpu = ocarina_output / 'generated-code/module'
  partition_sources = {'part1': ['common.c'], 'part2': ['common.c'], 'part3': ['queued-buffer.c']}
  smoke_flag = []
  receiver_filter = ['[sigada09] ']
elif ocarina_example == 'case-study-ardupilot'
  cpu = ocarina_output / 'generated-code/kernel'
  partition_sources = {'prs_gps': ['gps.c'], 'prs_mgmt': ['flt-mgmt.c'],
    'prs_throttle': ['throttle.c'], 'prs_yaw': ['yaw.c']}
  smoke_flag = ['-DPOK_ARDUPILOT_SMOKE_TEST=1']
  receiver_filter = ['[smoke] ']
elif ocarina_example == 'case-study-aerotech09'
  # The backend assigns pr2 partition ID zero (see pok_ports_by_partition).
  partition_sources = {'pr2': ['receive_temperature.c', 'send_order.c'],
    'pr1': ['receive_order.c', 'send_temperature.c']}
  smoke_flag = cross_arch ? [] : ['-DPOK_CASE_STUDY_SMOKE_TEST=1']
  receiver_filter = ['Receive temperature ']
elif ocarina_example == 'case-study-osadl11'
  partition_sources = {'sender': ['send.c'], 'receiver': ['receive.c']}
  smoke_flag = cross_arch ? [] : ['-DPOK_CASE_STUDY_SMOKE_TEST=1']
  receiver_filter = ['Received value ']
elif ocarina_example == 'ada-runtime'
  partition_sources = {'pr1': ['smoke.c']}
  smoke_flag = []
  receiver_filter = ['beep']
elif ocarina_example in ['heterogeneous-partitions', 'heterogeneous-partitions-second']
  example = meson.project_source_root() / 'examples/heterogeneous-partitions'
  if ocarina_example == 'heterogeneous-partitions'
    cpu = ocarina_output / 'generated-code/intel'
    partition_sources = {'part21': ['hello1.c'], 'part22': ['hello2.c']}
  else
    cpu = ocarina_output / 'generated-code/powerpc'
    partition_sources = {'part11': ['hello1.c'], 'part12': ['hello2.c']}
  endif
  smoke_flag = ['-DPOK_HETEROGENEOUS_SMOKE_TEST=1']
  receiver_filter = ['P']
elif ocarina_example in ['esterel', 'lustre-academic', 'simulink']
  if ocarina_example == 'simulink'
    partition_sources = {'pr2': ['add_waves.c'], 'pr1': ['handle_wave1.c', 'handle_wave2.c']}
  else
    cpu = ocarina_output / 'generated-code/pok_runtime'
    algorithm = ocarina_example == 'esterel' ? 'esterel-code/test2.c' : 'lustre-code/inc.c'
    partition_sources = {'producer_partition': ['send.c'],
                         'computer_partition': [algorithm],
                         'printer_partition': ['receive.c']}
  endif
  smoke_flag = ['-DPOK_LANGUAGE_SMOKE_TEST=1']
  receiver_filter = ['I receive ']
elif ocarina_example == 'libmath'
  partition_sources = {'pr1': ['applicationcode.c']}
  smoke_flag = ['-DPOK_LIBMATH_SMOKE_TEST=1']
  receiver_filter = ['sqrt ']
elif ocarina_example == 'debugging'
  partition_sources = {'part1': ['appcode.c']}
  smoke_flag = ['-DPOK_DEBUGGING_SMOKE_TEST=1']
  receiver_filter = ['[PART1] ']
elif ocarina_example == 'data-arrays2'
  partition_sources = {'pr2': ['receive.c'], 'pr1': ['send.c']}
  smoke_flag = []
  receiver_filter = ['Received value: ']
  extra_kernel += files('queueing-ports.c')
elif ocarina_example == 'data-arrays'
  # The generated deployment schedules and routes pr2 before pr1.
  partition_sources = {'pr2': ['receive.c'], 'pr1': ['send.c']}
  smoke_flag = ['-DPOK_DATA_ARRAYS_SMOKE_TEST=1']
  receiver_filter = ['Received value: ']
  extra_kernel += files('queueing-ports.c')
elif ocarina_example in ['middleware-queueing', 'middleware-queueing-timed', 'middleware-sampling', 'exceptions-handled', 'arinc653-queueing', 'arinc653-sampling']
  # As in data-arrays, the generator assigns partition 0 to pr2.
  partition_sources = {'pr2': ['receive.c'], 'pr1': ['send.c']}
  smoke_flag = ['-DPOK_EXCEPTIONS_SMOKE_TEST=1']
  if ocarina_example in ['arinc653-queueing', 'middleware-queueing']
    smoke_flag = ['-DPOK_QUEUEING_SMOKE_TEST=1']
  elif ocarina_example == 'middleware-queueing-timed'
    smoke_flag = ['-DPOK_TIMED_QUEUEING_SMOKE_TEST=1']
  elif ocarina_example in ['arinc653-sampling', 'middleware-sampling']
    smoke_flag = ['-DPOK_SAMPLING_SMOKE_TEST=1']
  endif
  receiver_filter = ['[smoke] ']
  extra_kernel += files('queueing-ports.c')
elif ocarina_example == 'arinc653-events'
  partition_sources = {'part1': ['ocarina/callbacks.c']}
  smoke_flag = []
  receiver_filter = ['[smoke] ']
elif ocarina_example in ['middleware-blackboard', 'middleware-buffer', 'middleware-buffer-timed', 'arinc653-buffer', 'arinc653-blackboard']
  partition_sources = {'part1': ['send.c', 'receive.c']}
  smoke_flag = ['-DPOK_LOCAL_IPC_SMOKE_TEST=1']
  receiver_filter = ['[smoke] ']
elif ocarina_example == 'partitions-scheduling'
  partition_sources = {'part1': ['hello1.c'], 'part2': ['hello2.c']}
  smoke_flag = ['-DPOK_PARTITIONS_SCHEDULING_SMOKE_TEST=1']
elif ocarina_example == 'arinc653-threads'
  partition_sources = {'part1': ['hello1.c', 'threadstart.c'], 'part2': ['hello2.c']}
  smoke_flag = ['-DPOK_ARINC653_THREADS_SMOKE_TEST=1']
  receiver_filter = ['[smoke] ']
else
  partition_sources = {'part1': ['hello1.c', 'threadstart.c'], 'part2': ['hello2.c']}
  smoke_flag = ['-DPOK_PARTITIONS_THREADS_SMOKE_TEST=1']
  receiver_filter = ['[smoke] ']
endif
foreach name, sources : partition_sources
  part = cpu / name
  args = base + ['-include', part / 'deployment.h', '-DPOK_OCARINA_NANOSECONDS=1']
  if ocarina_example == 'case-study-sigada09'
    args += ['-DPOK_NEEDS_TIME=1', '-DPOK_CONFIG_NEEDS_FUNC_MEMSET=1', '-Wno-enum-conversion', '-Wno-sign-compare', '-Wno-error=incompatible-pointer-types']
  endif
  if ocarina_distributed and name.endswith('_netif')
    args += ['-DPOK_NEEDS_LIBC_STDIO=1', '-include', meson.project_source_root() / 'libpok/drivers/rtl8029.h']
  endif
  if not cross_arch
    args += ['-DPOK_NEEDS_SHUTDOWN=1']
  endif
  # The generated activity uses libpok assertions even in the middle partition.
  if ocarina_example in ['esterel', 'lustre-academic'] and name == 'computer_partition'
    args += ['-DPOK_NEEDS_LIBC_STDIO=1']
  endif
  part_flags = smoke_flag
  if ocarina_example == 'case-study-sigada09' and name == 'part2'
    part_flags += ['-DPOK_SIGADA09_CEILING_SMOKE_TEST=1']
  elif ocarina_example == 'case-study-sigada09' and name == 'part3'
    part_flags += ['-DPOK_SIGADA09_BUFFER_SMOKE_TEST=1']
  endif
  if ocarina_example == 'case-study-mils' and sender and not name.endswith('_netif')
    # Distinct constant probes ensure a misrouted lane cannot pass.
    probes = {'sender_partition_secret': 101, 'sender_partition_topsecret': 202,
              'sender_partition_unclassified': 303}
    part_flags = ['-DPOK_MILS_PROBE=' + probes[name].to_string()]
  endif
  part_lib = libpok_c
  if ocarina_example == 'case-study-mils' and not name.endswith('_netif')
    args += ['-DPOK_NEEDS_LIBC_STDIO=1']
    protocols = meson.project_source_root() / 'libpok/protocols'
    args += ['-I' + protocols / 'des', '-Wno-error=implicit-fallthrough']
    part_lib += files(protocols / 'blowfish/blowfish.c', protocols / 'blowfish/bf_enc.c',
      protocols / 'blowfish/bf_skey.c', protocols / 'des/des.c',
      protocols / 'des/des_enc.c', protocols / 'des/set_key.c',
      protocols / 'ceasar/ceasar.c')
  endif
  lib = static_library(scenario + '-' + name + '-pok', part_lib,
    include_directories: libpok_includes, c_args: args)
  generated = files(part / 'main.c', part / 'activity.c', part / 'subprograms.c', part / 'gtypes.c')
  if (ocarina_example == 'case-study-sigada09' and name == 'part3') or ocarina_example in ['middleware-blackboard', 'middleware-buffer', 'middleware-buffer-timed', 'arinc653-buffer', 'arinc653-blackboard', 'arinc653-events']
    generated += files(part / 'deployment.c')
  endif
  if ocarina_example == 'esterel'
    args += ['-I' + example / 'esterel-code']
  elif ocarina_example == 'lustre-academic'
    args += ['-I' + example / 'lustre-code']
  endif
  user_sources = []
  foreach source : sources
    user_sources += files(example / source)
  endforeach
  extra_link_args = []
  partition_objects = []
  if ocarina_example == 'ada-runtime'
    gnatls = find_program('i686-linux-gnu-gnatls-15', required: false)
    if gnatls.found()
      ada_cc = find_program('i686-linux-gnu-gcc-15')
    else
      gnatls = find_program('gnatls')
      ada_cc = find_program('gcc')
    endif
    runtime_body = run_command(gnatls, '-a', '-s', 'i-c.ali', check: true).stdout().strip()
    ada_args = ['-c', '-m32', '-O1', '-fno-pie', '-fno-stack-protector']
    partition_objects += [custom_target('ada-compute',
      input: files(example / 'compute.adb'),
      depend_files: files(example / 'compute.ads'),
      output: ['compute.o', 'compute.ali'],
      command: [ada_cc] + ada_args + ['@INPUT@', '-o', '@OUTPUT0@'])[0]]
    partition_objects += [custom_target('ada-runtime-probe',
      input: files(example / 'runtime_probe.adb'),
      depend_files: files(example / 'runtime_probe.ads'),
      output: ['runtime_probe.o', 'runtime_probe.ali'],
      command: [ada_cc] + ada_args + ['@INPUT@', '-o', '@OUTPUT0@'])[0]]
    # Use the compiler's runtime source, not a Linux libgnat archive. Keep
    # only the scalar conversion and its dependencies at the partition link.
    partition_objects += [custom_target('ada-interfaces-c',
      input: files(runtime_body),
      depend_files: files(runtime_body.replace('.adb', '.ads')),
      output: ['i-c.o', 'i-c.ali'],
      command: [ada_cc] + ada_args + ['-gnatg', '-gnatyN', '-ffunction-sections',
                '-fdata-sections', '@INPUT@', '-o', '@OUTPUT0@'])[0]]
    extra_link_args = ['-Wl,--wrap=compute,--gc-sections']
  elif ocarina_example == 'case-study-sigada09' and ppc
    # The POK loader counts the entire packed ELF against partition capacity.
    extra_link_args = ['-Wl,--strip-debug']
  elif ocarina_example == 'exceptions-handled' and name == 'pr2'
    extra_link_args = ['-Wl,--wrap=main']
  endif
  partitions += executable(scenario + '-' + name + '.elf', generated, user_sources,
    include_directories: libpok_includes,
    objects: partition_objects,
    c_args: args + ['-I' + part, '-Wno-error'] + part_flags,
    link_with: lib,
    link_args: link_args + extra_link_args + ['-T', ld_dir / 'partition.lds'],
    link_depends: partition_lds)
endforeach

kernel_header = files(cpu / 'kernel/deployment.h')
kernel_args = ['-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1', '-include', cpu / 'kernel/deployment.h']
if ocarina_example == 'partitions-scheduling'
  # The trace callbacks need the guest clock, without interleaved RMS debug logs.
  kernel_args += ['-DPOK_NEEDS_GETTICK=1']
else
  kernel_args += ['-DPOK_NEEDS_DEBUG=1']
endif
if ocarina_distributed
  kernel_args += ['-DPOK_NEEDS_FLUSH_ON_WINDOWS=1']
endif
if not cross_arch
  kernel_args += ['-DPOK_NEEDS_SHUTDOWN=1']
endif
extra_kernel += files(cpu / 'kernel/deployment.c')
# The pinned Ocarina backend targets one CPU and omits processor settings.
asm_header = files('../../kernel/include/core/processor-count.h')
asm_args = ['-include', meson.project_source_root() / 'kernel/include/core/processor-count.h']
kernel_args += asm_args
if not cross_arch and not ocarina_distributed
  expected = files(ocarina_example + '-expected.txt')
endif

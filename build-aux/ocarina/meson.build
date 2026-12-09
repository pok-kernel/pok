cpu = ocarina_output / 'generated-code/cpu'
example = meson.project_source_root() / 'examples/data-arrays'
base = compile_args + ['-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1']
partitions = []
# The generated deployment schedules and routes pr2 before pr1.
foreach name, source : {'pr2': 'receive.c', 'pr1': 'send.c'}
  part = cpu / name
  args = base + ['-include', part / 'deployment.h', '-DPOK_NEEDS_SHUTDOWN=1', '-DPOK_OCARINA_NANOSECONDS=1']
  lib = static_library(scenario + '-' + name + '-pok', libpok_c,
    include_directories: libpok_includes, c_args: args)
  generated = files(part / 'main.c', part / 'activity.c', part / 'subprograms.c', part / 'gtypes.c')
  partitions += executable(scenario + '-' + name + '.elf', generated, files(example / source),
    include_directories: libpok_includes,
    c_args: args + ['-I' + part, '-DPOK_DATA_ARRAYS_SMOKE_TEST=1', '-Wno-error'],
    link_with: lib,
    link_args: link_args + ['-T', (meson.project_source_root() / 'misc/ldscripts/x86/x86-qemu/partition.lds')],
    link_depends: partition_lds)
endforeach

kernel_header = files(cpu / 'kernel/deployment.h')
kernel_args = ['-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1', '-include', cpu / 'kernel/deployment.h', '-DPOK_NEEDS_DEBUG=1', '-DPOK_NEEDS_SHUTDOWN=1']
extra_kernel = files(cpu / 'kernel/deployment.c', 'data-arrays-ports.c')
asm_header = []
asm_args = ['-DPOK_CONFIG_NB_PROCESSORS=1']
kernel_args += asm_args
expected = files('data-arrays-expected.txt')

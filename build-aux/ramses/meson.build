queue = ramses_output / 'ws/queue'
cpu = queue / 'output/generated-code/pok/cpu'
runtime = ramses_output / 'runtime/core/c_src'
arinc = ramses_output / 'runtime/arinc653/c_src'
runtime_sources = files(
  runtime / 'aadl_ports_standard.c', runtime / 'aadl_error.c',
  runtime / 'aadl_dispatch.c', runtime / 'aadl_runtime_debug.c',
  runtime / 'aadl_ports.c', runtime / 'aadl_modes_standard.c',
  arinc / 'aadl_ports_standard_arinc653.c', arinc / 'aadl_dispatch_arinc653.c',
)
# Match the adapted routing table and schedule, not the order in generated Makefiles.
partitions = []
foreach name : ['pr1', 'pr2']
  part = cpu / name
  base = compile_args + ['-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1']
  # RAMSES calls the AADL user entry points without declaring them.
  args = base + ['-include', part / 'main.h', '-include', meson.current_source_dir() / 'user.h']
  lib = static_library(scenario + '-' + name + '-pok', libpok_c,
    include_directories: libpok_includes, c_args: base + ['-Wno-error=enum-conversion', '-Wno-error=sign-compare', '-Wno-error=cpp', '-include', part / 'pok-config.h'])
  sources = files(part / 'main.c', part / 'activity.c', part / 'subprograms.c',
    part / 'gtypes.c', part / 'globals.c')
  sources += files('payload.c')
  # The pinned generator and runtime emit warnings under current GCC.
  partitions += executable(scenario + '-' + name + '.elf', sources, runtime_sources,
    include_directories: libpok_includes,
    c_args: args + ['-Wno-error', '-DUSE_ARINC653', '-DUSE_POK', '-DGENERATED_CODE_PATH',
      '-I' + meson.project_source_root(), '-I' + part, '-I' + queue, '-I' + runtime, '-I' + arinc],
    link_with: lib,
    link_args: link_args + ['-T', (meson.project_source_root() / 'misc/ldscripts/x86/x86-qemu/partition.lds')],
    link_depends: partition_lds)
endforeach

kernel_header = files(cpu / 'kernel/deployment.h')
kernel_args = ['-include', cpu / 'kernel/deployment.h']
extra_kernel = files(cpu / 'kernel/routing.c')
# Limit the warning exception to generated routing code.
routing = static_library(scenario + '-routing', extra_kernel,
  include_directories: kernel_includes, c_args: compile_args + kernel_args + ['-Wno-error'])
extra_kernel = []
deployment_libs = [routing]
asm_header = []
asm_args = ['-DPOK_CONFIG_NB_PROCESSORS=1']
expected = files('expected.txt')

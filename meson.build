project('POK', 'c', meson_version: '>=1.3.0', default_options: ['buildtype=debug', 'b_staticpic=false'])

fs = import('fs')
python = import('python').find_installation('python3', modules: ['yaml'])
ppc = host_machine.cpu_family() == 'ppc'
sparc = host_machine.cpu_family() == 'sparc'
arm = host_machine.cpu_family() == 'arm'
riscv = host_machine.cpu_family() == 'riscv32'
small_partitions = arm or riscv
rp2350 = arm and meson.get_external_property('board', '') == 'pico2'
rp2350_qemu = get_option('rp2350_qemu')
if rp2350_qemu and not (rp2350 or riscv)
  error('The RP2350 QEMU test requires the Pico 2 cross file')
endif
arm_rtt = get_option('stm32l475_console') == 'rtt'
if arm_rtt and (not arm or rp2350)
  error('The RTT console requires the B-L475E-IOT01A cross file')
endif
if arm
  objcopy = find_program('arm-none-eabi-objcopy')
  qemu_arm = find_program('qemu-system-arm', required: rp2350_qemu)
  bsp = rp2350 ? 'arm/pico2' : 'arm/b-l475e-iot01a'
elif riscv
  objcopy = find_program('objcopy')
  bsp = 'riscv/pico2'
  qemu_riscv = find_program('qemu-system-riscv32', required: rp2350_qemu)
elif sparc
  objcopy = find_program('sparc64-linux-gnu-objcopy')
  bsp = 'sparc/leon3'
else
  objcopy = ppc ? find_program('powerpc-linux-gnu-objcopy') : find_program('objcopy')
  bsp = ppc ? 'ppc/prep' : 'x86/x86-qemu'
endif
cross_arch = ppc or sparc or small_partitions

if not cross_arch
  arinc653_time = executable('arinc653-time-test',
    'testsuite/unitary_tests/arinc653-time.c',
    'libpok/arinc653/time.c',
    include_directories: include_directories('libpok/include'),
    c_args: ['-DPOK_NEEDS_ARINC653_TIME'])
  test('APEX timed wait preserves delay and rejects invalid values', arinc653_time)

  apex_period_time = executable('apex-period-time-test',
    'testsuite/unitary_tests/apex-period-time.c',
    include_directories: include_directories('kernel/include'),
    c_args: ['-DPOK_ARCH_X86'])
  test('APEX periodic wait checks release and deadline bounds', apex_period_time)

  framed_queue_restart = executable('framed-queue-restart-test',
    'testsuite/unitary_tests/framed-queue-restart.c',
    'kernel/core/lockobj.c',
    'kernel/middleware/portutils.c',
    include_directories: include_directories('kernel/include', 'abi'),
    c_args: ['-DPOK_ARCH_X86', '-DPOK_NEEDS_PORTS_QUEUEING',
      '-DPOK_CONFIG_NB_PROCESSORS=1', '-DPOK_CONFIG_NB_PARTITIONS=2',
      '-DPOK_CONFIG_NB_PORTS=3', '-DPOK_CONFIG_NB_THREADS=6',
      '-DPOK_CONFIG_NB_LOCKOBJECTS=0', '-fno-builtin',
      '-ffunction-sections', '-fdata-sections', '-Wno-pointer-to-int-cast'],
    link_args: ['-Wl,--gc-sections'])
  test('Framed queue restart drops old waiters and grants', framed_queue_restart)

  apex_error_routing = executable('apex-error-routing-test',
    'testsuite/unitary_tests/apex-error-routing.c',
    'kernel/core/error.c',
    include_directories: include_directories('kernel/include', 'abi'),
    c_args: ['-DPOK_ARCH_X86', '-DPOK_CONFIG_NB_PROCESSORS=1',
      '-DPOK_CONFIG_NB_PARTITIONS=2', '-DPOK_CONFIG_NB_THREADS=6',
      '-DPOK_USE_GENERATED_PARTITION_ERROR_HANDLER', '-fno-builtin',
      '-ffunction-sections', '-fdata-sections'],
    link_args: ['-Wl,--gc-sections'])
  test('APEX application error routes to process handler or partition HM', apex_error_routing)

  apex_process_error_fifo = executable('apex-process-error-fifo-test',
    'testsuite/unitary_tests/apex-process-error-fifo.c',
    include_directories: include_directories('kernel/include'),
    c_args: ['-DPOK_ARCH_X86', '-DPOK_CONFIG_NB_PROCESSORS=1'])
  test('APEX process error FIFO preserves arrival order', apex_process_error_fifo)

  string_compare = executable('string-compare-test',
    'testsuite/unitary_tests/string-compare.c',
    'libpok/libc/string/strcmp.c',
    include_directories: include_directories('libpok/include'),
    c_args: ['-fno-builtin', '-fsigned-char',
      '-DPOK_CONFIG_NEEDS_FUNC_STRCMP', '-DPOK_CONFIG_NEEDS_FUNC_STRNCMP',
      '-Dstrcmp=pok_test_strcmp', '-Dstrncmp=pok_test_strncmp'])
  test('String comparison uses unsigned byte ordering', string_compare)

  string_equal = executable('string-equal-test',
    'testsuite/unitary_tests/string-equal.c',
    'libpok/libc/string/streq.c',
    include_directories: include_directories('libpok/include'),
    c_args: ['-fno-builtin'])
  test('String equality rejects prefixes', string_equal)

  string_atoi = executable('string-atoi-test',
    'testsuite/unitary_tests/string-atoi.c',
    'libpok/libc/string/atoi.c',
    include_directories: include_directories('libpok/include'),
    c_args: ['-fno-builtin', '-DPOK_CONFIG_NEEDS_FUNC_ATOI', '-Datoi=pok_test_atoi'])
  test('atoi converts the initial signed decimal number', string_atoi)

  string_strncpy = executable('string-strncpy-test',
    'testsuite/unitary_tests/string-strncpy.c',
    'libpok/libc/string/strcpy.c',
    include_directories: include_directories('libpok/include'),
    c_args: ['-fno-builtin', '-DPOK_CONFIG_NEEDS_FUNC_STRNCPY', '-Dstrncpy=pok_test_strncpy'])
  test('strncpy pads short sources without copying past the limit', string_strncpy)

  osadl11_receiver = executable('osadl11-receiver-test',
    'testsuite/unitary_tests/osadl11-receiver.c',
    'examples/case-study-osadl11/receive.c',
    include_directories: include_directories('libpok/include'))
  test('OSADL11 receiver skips zero divisor', python,
    args: [files('testsuite/unitary_tests/check-osadl11-receiver.py'), osadl11_receiver])
endif
ld_dir = meson.project_source_root() / 'misc/ldscripts' / bsp

qemu = find_program('qemu-system-i386', required: not cross_arch)
gen_deployment = files('misc/gen_deployment')
pack = files('build-aux/pack-partitions.py')
runner = files('build-aux/test-image.py')
partition_lds = files('misc/ldscripts/' / bsp / 'partition.lds')
kernel_lds = files('misc/ldscripts/' / bsp / 'kernel.lds')
kernel_includes = include_directories('kernel/include', 'abi')
libpok_includes = include_directories('libpok/include', 'abi')
# Keep the legacy optimization level; higher levels can emit libgcc calls.
compile_args = (small_partitions ? [] : ['-m32']) + ['-Wall', '-Wextra', '-Werror', '-O1', '-nostdinc', '-iwithprefix', 'include', '-fno-builtin',
  ('-DPOK_ARCH_' + bsp.split('/')[0].to_upper()), '-fno-stack-protector', '-ffreestanding', '-fno-pie']
link_args = ['-m32', '-nostdlib', '-static', '-no-pie']
if arm
  arm_cpu = [('-mcpu=' + (rp2350 ? 'cortex-m33' : 'cortex-m4')), '-mthumb', '-mfloat-abi=soft']
  compile_args = compile_args + arm_cpu + [
    '-DPOK_PRINTF_INTEGER_ONLY', '-ffunction-sections', '-fdata-sections']
  if rp2350
    compile_args += ['-DPOK_ARM_RP2350']
    if rp2350_qemu
      compile_args += ['-DPOK_RP2350_QEMU']
    endif
  endif
  link_args = arm_cpu + ['-nostdlib', '-static', '-Wl,--gc-sections,-z,noexecstack', '-lgcc']
elif riscv
  riscv_cpu = ['-march=rv32imac_zicsr_zifencei', '-mabi=ilp32', '-mno-relax', '-msmall-data-limit=0']
  compile_args += riscv_cpu + ['-DPOK_PRINTF_INTEGER_ONLY', '-ffunction-sections', '-fdata-sections']
  link_args = riscv_cpu + ['-nostdlib', '-static', '-Wl,--gc-sections,-z,noexecstack', '-lgcc']
  if rp2350_qemu
    compile_args += ['-DPOK_RP2350_RISCV_QEMU', '-DPOK_PEER_DATA=0x8020c000u']
    link_args += ['-Wl,--defsym,pok_flash_base=0x80000000,--defsym,pok_ram_base=0x80200000']
  else
    link_args += ['-Wl,--defsym,pok_flash_base=0x10000000,--defsym,pok_ram_base=0x20000000']
  endif
endif
if cross_arch
  link_args += ['-Wl,--build-id=none']
endif

if ppc
  compile_args += ['-msoft-float', '-DPOK_PRINTF_INTEGER_ONLY']
endif

if sparc
  compile_args += ['-mcpu=v8', '-mno-app-regs', '-I' + meson.project_source_root() / 'kernel/arch/sparc/leon3']
endif

kernel_c = files(
  'kernel/core/partition.c',
  'kernel/core/debug.c',
  'kernel/core/kernel.c',
  'kernel/core/lockobj.c',
  'kernel/core/thread.c',
  'kernel/core/instrumentation.c',
  'kernel/core/sched.c',
  'kernel/core/time.c',
  'kernel/core/syscall.c',
  'kernel/core/error.c',
  'kernel/core/loader.c',
  'kernel/core/boot.c',
  'kernel/core/cons.c',
  'kernel/core/assert.c',
  'kernel/core/multiprocessing.c',
  'kernel/middleware/portqueueingcreate.c',
  'kernel/middleware/portqueueingsend.c',
  'kernel/middleware/portqueueingreceive.c',
  'kernel/middleware/portqueueingid.c',
  'kernel/middleware/portqueueingstatus.c',
  'kernel/middleware/portsamplingcreate.c',
  'kernel/middleware/portsamplingid.c',
  'kernel/middleware/portsamplingread.c',
  'kernel/middleware/portsamplingwrite.c',
  'kernel/middleware/portsamplingstatus.c',
  'kernel/middleware/portvirtualid.c',
  'kernel/middleware/portvirtualnbdestinations.c',
  'kernel/middleware/portvirtualdestination.c',
  'kernel/middleware/portvirtualgetglobal.c',
  'kernel/middleware/portflushall.c',
  'kernel/middleware/portinit.c',
  'kernel/middleware/portcreate.c',
  'kernel/middleware/portutils.c',
  'kernel/middleware/portvirtualutils.c',
  'kernel/middleware/queueinit.c',
  'kernel/middleware/ressources.c',
  'kernel/drivers/rtl8029.c',
  'kernel/libc/memcpy.c',
  'kernel/libc/memset.c',
  'kernel/libc/__udivdi3.c',
  'kernel/libc/__umoddi3.c',
  'kernel/libc/printf.c',
  'kernel/libc/strlen.c',
  'kernel/libc/strcmp.c',
)
if ppc
  kernel_c += files(
    'kernel/arch/ppc/arch.c', 'kernel/arch/ppc/timer.c',
    'kernel/arch/ppc/thread.c', 'kernel/arch/ppc/space.c',
    'kernel/arch/ppc/syscalls.c', 'kernel/arch/ppc/prep/bsp.c',
    'kernel/arch/ppc/prep/cons.c',
  )
elif arm
  kernel_c += files('kernel/arch/arm/arch.c')
  if rp2350
    kernel_c += files(rp2350_qemu ? 'kernel/arch/arm/rp2350-qemu.c' : 'kernel/arch/rp2350/bsp.c')
  else
    kernel_c += files(arm_rtt ? 'kernel/arch/arm/stm32l475-rtt.c' : 'kernel/arch/arm/stm32l475.c')
  endif
elif riscv
  kernel_c += files('kernel/arch/riscv/arch.c',
    rp2350_qemu ? 'kernel/arch/riscv/rp2350-qemu.c' : 'kernel/arch/rp2350/bsp.c')
elif sparc
  kernel_c += files(
    'kernel/arch/sparc/arch.c', 'kernel/arch/sparc/space.c',
    'kernel/arch/sparc/traps.c', 'kernel/arch/sparc/thread.c',
    'kernel/arch/sparc/syscalls.c', 'kernel/arch/sparc/leon3/cons.c',
    'kernel/arch/sparc/leon3/timer.c', 'kernel/arch/sparc/leon3/bsp.c',
  )
else
  kernel_c += files(
  'kernel/arch/x86/arch.c',
  'kernel/arch/x86/ap.c',
  'kernel/arch/x86/gdt.c',
  'kernel/arch/x86/event.c',
  'kernel/arch/x86/ipi.c',
  'kernel/arch/x86/thread.c',
  'kernel/arch/x86/space.c',
  'kernel/arch/x86/syscalls.c',
  'kernel/arch/x86/interrupt.c',
  'kernel/arch/x86/pci.c',
  'kernel/arch/x86/exceptions.c',
  'kernel/arch/x86/divisionbyzeroerror.c',
  'kernel/arch/x86/multiprocessing.c',
  'kernel/arch/x86/x86-qemu/cons.c',
  'kernel/arch/x86/x86-qemu/bsp.c',
  'kernel/arch/x86/x86-qemu/pm.c',
  'kernel/arch/x86/x86-qemu/pic.c',
  'kernel/arch/x86/x86-qemu/pit.c',
  'kernel/arch/x86/x86-qemu/shutdown.c',
)

endif

kernel_asm = ppc ? files('kernel/arch/ppc/entry.S', 'kernel/arch/ppc/cswitch.S') : files(
  'kernel/arch/x86/start_ap.S',
  'kernel/arch/x86/x86-qemu/entry.S',
)

libpok_arch = ppc ? files('libpok/arch/ppc/arch.c', 'libpok/arch/ppc/syscall.S') : files(
  'libpok/arch/x86/arch.c',
  'libpok/arch/x86/ioports.c',
  'libpok/arch/x86/pci.c',
  'libpok/arch/x86/syscall.c',
  'libpok/arch/x86/divisionbyzeroerror.c',
)
if arm
  kernel_asm = files('kernel/arch/arm/entry.S')
  libpok_arch = files('libpok/arch/arm/arch.c', 'libpok/arch/arm/syscall.S')
elif riscv
  kernel_asm = files('kernel/arch/riscv/entry.S')
  libpok_arch = files('libpok/arch/riscv/syscall.S', 'libpok/arch/riscv/arch.c')
elif sparc
  kernel_asm = files('kernel/arch/sparc/entry.S', 'kernel/arch/sparc/regwin.S')
  libpok_arch = files('libpok/arch/sparc/arch.c', 'libpok/arch/sparc/syscall.S')
endif
libpok_c = libpok_arch + files(
  'libpok/core/allocator.c',
  'libpok/core/assert.c',
  'libpok/core/timecomputedeadline.c',
  'libpok/core/timeget.c',
  'libpok/core/eventlock.c',
  'libpok/core/errno.c',
  'libpok/core/eventunlock.c',
  'libpok/core/eventcreate.c',
  'libpok/core/eventwait.c',
  'libpok/core/eventsignal.c',
  'libpok/core/eventbroadcast.c',
  'libpok/core/errorlog.c',
  'libpok/core/errorget.c',
  'libpok/core/errorraise.c',
  'libpok/core/errorhandlercreate.c',
  'libpok/core/errorhandlerworker.c',
  'libpok/core/errorignore.c',
  'libpok/core/errorconfirm.c',
  'libpok/core/main.c',
  'libpok/core/mutexcreate.c',
  'libpok/core/mutextrylock.c',
  'libpok/core/mutexlock.c',
  'libpok/core/mutexunlock.c',
  'libpok/core/semcreate.c',
  'libpok/core/semsignal.c',
  'libpok/core/semstatus.c',
  'libpok/core/semwait.c',
  'libpok/core/shutdown.c',
  'libpok/core/threadcreate.c',
  'libpok/core/threadattrinit.c',
  'libpok/core/threadperiod.c',
  'libpok/core/threadsleep.c',
  'libpok/core/threadstatus.c',
  'libpok/core/threaddelayedstart.c',
  'libpok/core/threadid.c',
  'libpok/core/threadpriority.c',
  'libpok/core/threadresume.c',
  'libpok/drivers/rtl8029.c',
  'libpok/middleware/blackboardcreate.c',
  'libpok/middleware/blackboardclear.c',
  'libpok/middleware/blackboarddisplay.c',
  'libpok/middleware/blackboardid.c',
  'libpok/middleware/blackboardstatus.c',
  'libpok/middleware/blackboardinit.c',
  'libpok/middleware/blackboardread.c',
  'libpok/middleware/bufferinit.c',
  'libpok/middleware/bufferid.c',
  'libpok/middleware/bufferstatus.c',
  'libpok/middleware/buffersend.c',
  'libpok/middleware/bufferreceive.c',
  'libpok/middleware/buffercreate.c',
  'libpok/middleware/portsamplingcreate.c',
  'libpok/middleware/portsamplingread.c',
  'libpok/middleware/portsamplingwrite.c',
  'libpok/middleware/portqueueingcreate.c',
  'libpok/middleware/portqueueingreceive.c',
  'libpok/middleware/portqueueingsend.c',
  'libpok/middleware/portvirtualcreate.c',
  'libpok/middleware/portvirtualdestination.c',
  'libpok/middleware/portvirtualnbdestinations.c',
  'libpok/middleware/portvirtualgetglobal.c',
  'libpok/middleware/portvirtualutils.c',
  'libpok/middleware/ressources.c',
  'libpok/arinc653/process.c',
  'libpok/arinc653/time.c',
  'libpok/arinc653/buffer.c',
  'libpok/arinc653/blackboard.c',
  'libpok/arinc653/queueing.c',
  'libpok/arinc653/sampling.c',
  'libpok/arinc653/semaphore.c',
  'libpok/arinc653/partition.c',
  'libpok/arinc653/error.c',
  'libpok/arinc653/event.c',
  'libpok/arinc653/arincutils.c',
  'libpok/libm/acos.c',
  'libpok/libm/acosf.c',
  'libpok/libm/acosh.c',
  'libpok/libm/acoshf.c',
  'libpok/libm/asinh.c',
  'libpok/libm/asinhf.c',
  'libpok/libm/atanh.c',
  'libpok/libm/atanhf.c',
  'libpok/libm/asin.c',
  'libpok/libm/asinf.c',
  'libpok/libm/atan2.c',
  'libpok/libm/atan2f.c',
  'libpok/libm/atan.c',
  'libpok/libm/atanf.c',
  'libpok/libm/cbrt.c',
  'libpok/libm/cbrtf.c',
  'libpok/libm/ceil.c',
  'libpok/libm/ceilf.c',
  'libpok/libm/copysign.c',
  'libpok/libm/copysignf.c',
  'libpok/libm/cos.c',
  'libpok/libm/cosf.c',
  'libpok/libm/cosh.c',
  'libpok/libm/coshf.c',
  'libpok/libm/drem.c',
  'libpok/libm/dremf.c',
  'libpok/libm/exp.c',
  'libpok/libm/expf.c',
  'libpok/libm/e_acos.c',
  'libpok/libm/e_acosf.c',
  'libpok/libm/e_acosh.c',
  'libpok/libm/e_acoshf.c',
  'libpok/libm/e_asin.c',
  'libpok/libm/e_asinf.c',
  'libpok/libm/e_atan2.c',
  'libpok/libm/e_atan2f.c',
  'libpok/libm/e_atanh.c',
  'libpok/libm/e_atanhf.c',
  'libpok/libm/e_cosh.c',
  'libpok/libm/e_coshf.c',
  'libpok/libm/e_exp.c',
  'libpok/libm/e_expf.c',
  'libpok/libm/e_fmod.c',
  'libpok/libm/e_fmodf.c',
  'libpok/libm/e_hypot.c',
  'libpok/libm/e_hypotf.c',
  'libpok/libm/e_j0.c',
  'libpok/libm/e_j0f.c',
  'libpok/libm/e_j1.c',
  'libpok/libm/e_j1f.c',
  'libpok/libm/e_jn.c',
  'libpok/libm/e_jnf.c',
  'libpok/libm/e_lgamma_r.c',
  'libpok/libm/e_lgammaf_r.c',
  'libpok/libm/e_log.c',
  'libpok/libm/e_log10.c',
  'libpok/libm/e_log10f.c',
  'libpok/libm/e_log2.c',
  'libpok/libm/e_log2f.c',
  'libpok/libm/e_logf.c',
  'libpok/libm/e_pow.c',
  'libpok/libm/e_powf.c',
  'libpok/libm/e_rem_pio2.c',
  'libpok/libm/e_rem_pio2f.c',
  'libpok/libm/e_remainder.c',
  'libpok/libm/e_remainderf.c',
  'libpok/libm/e_scalb.c',
  'libpok/libm/e_scalbf.c',
  'libpok/libm/e_sinh.c',
  'libpok/libm/e_sinhf.c',
  'libpok/libm/e_sqrt.c',
  'libpok/libm/e_sqrtf.c',
  'libpok/libm/k_cos.c',
  'libpok/libm/k_cosf.c',
  'libpok/libm/k_rem_pio2.c',
  'libpok/libm/k_rem_pio2f.c',
  'libpok/libm/k_sin.c',
  'libpok/libm/k_sinf.c',
  'libpok/libm/k_standard.c',
  'libpok/libm/k_tan.c',
  'libpok/libm/k_tanf.c',
  'libpok/libm/erf.c',
  'libpok/libm/erff.c',
  'libpok/libm/expm1.c',
  'libpok/libm/expm1f.c',
  'libpok/libm/fabs.c',
  'libpok/libm/fabsf.c',
  'libpok/libm/finite.c',
  'libpok/libm/finitef.c',
  'libpok/libm/floor.c',
  'libpok/libm/floorf.c',
  'libpok/libm/fmod.c',
  'libpok/libm/fmodf.c',
  'libpok/libm/fpclassify.c',
  'libpok/libm/frexp.c',
  'libpok/libm/frexpf.c',
  'libpok/libm/gamma.c',
  'libpok/libm/gammaf.c',
  'libpok/libm/gamma_r.c',
  'libpok/libm/gammaf_r.c',
  'libpok/libm/hypot.c',
  'libpok/libm/hypotf.c',
  'libpok/libm/infinity.c',
  'libpok/libm/ilogb.c',
  'libpok/libm/ilogbf.c',
  'libpok/libm/isnan.c',
  'libpok/libm/isnanf.c',
  'libpok/libm/j0.c',
  'libpok/libm/j0f.c',
  'libpok/libm/j1.c',
  'libpok/libm/j1f.c',
  'libpok/libm/jn.c',
  'libpok/libm/jnf.c',
  'libpok/libm/ldexp.c',
  'libpok/libm/ldexpf.c',
  'libpok/libm/log.c',
  'libpok/libm/logf.c',
  'libpok/libm/log2.c',
  'libpok/libm/log2f.c',
  'libpok/libm/log1p.c',
  'libpok/libm/log1pf.c',
  'libpok/libm/lgamma.c',
  'libpok/libm/lgammaf.c',
  'libpok/libm/lgamma_r.c',
  'libpok/libm/lgammaf_r.c',
  'libpok/libm/log10.c',
  'libpok/libm/log10f.c',
  'libpok/libm/matherr.c',
  'libpok/libm/modf.c',
  'libpok/libm/modff.c',
  'libpok/libm/nextafter.c',
  'libpok/libm/nextafterf.c',
  'libpok/libm/pow.c',
  'libpok/libm/powf.c',
  'libpok/libm/remainder.c',
  'libpok/libm/remainderf.c',
  'libpok/libm/rint.c',
  'libpok/libm/rintf.c',
  'libpok/libm/round.c',
  'libpok/libm/roundf.c',
  'libpok/libm/scalbf.c',
  'libpok/libm/scalb.c',
  'libpok/libm/scalbn.c',
  'libpok/libm/scalbnf.c',
  'libpok/libm/signgam.c',
  'libpok/libm/significand.c',
  'libpok/libm/significandf.c',
  'libpok/libm/sin.c',
  'libpok/libm/sinf.c',
  'libpok/libm/sinh.c',
  'libpok/libm/sinhf.c',
  'libpok/libm/sqrt.c',
  'libpok/libm/sqrtf.c',
  'libpok/libm/tan.c',
  'libpok/libm/tanf.c',
  'libpok/libm/tanh.c',
  'libpok/libm/tanhf.c',
  'libpok/libm/trunc.c',
  'libpok/libm/truncf.c',
  'libpok/protocols/blowfish/bf_enc.c',
  'libpok/protocols/blowfish/bf_skey.c',
  'libpok/protocols/blowfish/blowfish.c',
  'libpok/protocols/ceasar/ceasar.c',
  'libpok/protocols/des/des.c',
  'libpok/protocols/des/des_enc.c',
  'libpok/protocols/des/set_key.c',
  'libpok/libc/string/itoa.c',
  'libpok/libc/string/atoi.c',
  'libpok/libc/string/memcpy.c',
  'libpok/libc/string/memset.c',
  'libpok/libc/string/memcmp.c',
  'libpok/libc/string/strcmp.c',
  'libpok/libc/string/strcpy.c',
  'libpok/libc/string/streq.c',
  'libpok/libc/string/strlen.c',
  'libpok/libc/stdio/printf.c',
  'libpok/libc/stdio/getchar.c',
  'libpok/libc/stdlib/rand.c',
  'libpok/libc/stdlib/free.c',
  'libpok/libc/stdlib/malloc.c',
  'libpok/libc/stdlib/calloc.c',
  'libpok/libc/misc/__udivdi3.c',
  'libpok/libc/misc/__umoddi3.c',
)

scenarios = ppc ? ['ppc_hello'] : get_option('pok_tests')
if not cross_arch and get_option('apex_assigned_cores_probe')
  scenarios += ['smp_assigned_cores']
endif
if not cross_arch and scenarios.contains('arinc653_buffer_lifecycle')
  scenarios += ['arinc653_buffer_reservations']
endif
if not cross_arch and get_option('apex_framed_queue_waiter_probe')
  scenarios += ['arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive']
endif
if ppc and get_option('prep_warm_recovery')
  scenarios += ['arinc653_errors', 'arinc653_errors_numeric']
  if get_option('apex_framed_queue_waiter_probe')
    scenarios += ['arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive']
  endif
endif
if ppc and get_option('prep_apex_time')
  scenarios += ['arinc653_time', 'arinc653_time_rr']
endif
if ppc and get_option('prep_apex_partition')
  scenarios += ['arinc653_partition']
endif
if ppc and get_option('prep_apex_process')
  scenarios += ['arinc653_process']
endif
if ppc and get_option('prep_apex_sampling')
  scenarios += ['arinc653_sampling']
endif
if ppc and get_option('prep_apex_event')
  scenarios += ['arinc653_event_lifecycle']
endif
if ppc and get_option('prep_apex_buffer')
  scenarios += ['arinc653_buffer_lifecycle', 'arinc653_buffer_reservations']
endif
if ppc and get_option('prep_apex_blackboard')
  scenarios += ['arinc653_blackboard_lifecycle']
endif
if ppc and get_option('prep_apex_semaphore')
  scenarios += ['arinc653_resource_lifecycle']
endif
ramses_output = get_option('ramses_output')
if ramses_output != ''
  scenarios += ['ramses_queueing']
endif
ocarina_output = get_option('ocarina_output')
ocarina_example = get_option('ocarina_example')
ocarina_distributed = ocarina_example in ['network', 'case-study-osadl11-distributed', 'case-study-mils']
ocarina_scenario = 'ocarina_' + ocarina_example.replace('-', '_')
if ocarina_distributed
  ocarina_scenario += '_' + get_option('ocarina_node')
endif
if ocarina_output != ''
  if (ocarina_example == 'partitions-scheduling' and not ppc) or (sparc and ocarina_example not in ['case-study-aerotech09', 'case-study-osadl11']) or (ocarina_example == 'data-arrays2' and not ppc) or (ppc and ocarina_example not in ['partitions-scheduling', 'data-arrays2', 'case-study-aerotech09', 'case-study-osadl11', 'case-study-sigada09'])
    error('Unsupported architecture for Ocarina example ' + ocarina_example)
  endif
  scenarios += [ocarina_scenario]
endif
spar_output = get_option('spar_output')
spar_example = get_option('spar_example')
arm_lab = 'stm32l475-lab'
arm_ada_lab = 'stm32l475-lab-ada'
arm_labs = [arm_lab, arm_ada_lab]
arm_aadl = spar_output != '' and spar_example in (['stm32l475-schedule'] + arm_labs)
if spar_output != '' and arm_labs.contains(spar_example) and not get_option('pok_examples').contains(spar_example)
  error('Select the lab with -Dpok_examples=' + spar_example)
endif
if arm_aadl and (not arm or rp2350)
  error('The STM32 AADL example requires the B-L475E-IOT01A cross file')
endif
if spar_output != '' and not arm_aadl
  scenarios += ['spar_data_arrays']
endif
if sparc
  scenarios = ['sparc_hello'] + (ocarina_output != '' ? [ocarina_scenario] : [])
  if get_option('leon3_warm_recovery')
    scenarios += ['arinc653_errors', 'arinc653_errors_numeric']
    if get_option('apex_framed_queue_waiter_probe')
      scenarios += ['arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive']
    endif
  endif
  if get_option('leon3_apex_time')
    scenarios += ['arinc653_time', 'arinc653_time_rr']
  endif
  if get_option('leon3_apex_partition')
    scenarios += ['arinc653_partition']
  endif
  if get_option('leon3_apex_process')
    scenarios += ['arinc653_process']
  endif
  if get_option('leon3_apex_sampling')
    scenarios += ['arinc653_sampling']
  endif
  if get_option('leon3_apex_event')
    scenarios += ['arinc653_event_lifecycle']
  endif
  if get_option('leon3_apex_buffer')
    scenarios += ['arinc653_buffer_lifecycle', 'arinc653_buffer_reservations']
  endif
  if get_option('leon3_apex_blackboard')
    scenarios += ['arinc653_blackboard_lifecycle']
  endif
  if get_option('leon3_apex_semaphore')
    scenarios += ['arinc653_resource_lifecycle']
  endif
endif
if (ppc and get_option('prep_mutex_ceiling')) or (sparc and get_option('leon3_mutex_ceiling'))
  scenarios += ['mutex_ceiling']
endif
if (ppc and get_option('prep_apex_framed_queue')) or (sparc and get_option('leon3_apex_framed_queue'))
  scenarios += ['apex_framed_queueing']
endif
if get_option('apex_framed_queue_waiter_probe')
  if not (not cross_arch or ((ppc or sparc) and scenarios.contains('apex_framed_queueing')))
    error('The generic waiter probe needs x86 or an enabled PReP/LEON3 framed queue fixture')
  endif
  if ppc or sparc
    scenarios += ['apex_framed_queueing_suspend', 'apex_framed_queueing_sender_suspend']
  endif
  scenarios += ['apex_framed_queueing_waiter_order', 'apex_framed_queueing_receiver_priority', 'apex_framed_queueing_receiver_priority_tie', 'apex_framed_queueing_clear_grant', 'apex_framed_queueing_stop_grant', 'apex_framed_queueing_sender_order', 'apex_framed_queueing_sender_priority']
endif
# Fault tests reuse the schedule deployment, with a different probe in B.
arm_fault_probes = {
  'stm32l475-mpu-peer': 'PEER',
  'stm32l475-mpu-kernel': 'KERNEL',
  'stm32l475-mpu-mmio': 'MMIO',
  'stm32l475-mpu-code': 'CODE',
  'stm32l475-mpu-xn': 'XN',
  'stm32l475-fault-usage': 'USAGE',
}
arm_examples = ['stm32l475-hello', 'stm32l475-schedule']
if rp2350 or riscv
  if ramses_output != '' or ocarina_output != '' or spar_output != ''
    error('Pico 2 currently supports only handwritten deployments')
  endif
  arm_examples = [riscv ? 'rp2350-riscv-schedule' : 'rp2350-schedule']
  scenarios = get_option('pok_examples').length() == 0 ? arm_examples : []
  if rp2350_qemu and scenarios.length() != 0
    scenarios += [riscv ? 'rp2350-riscv-sampling' : 'rp2350-sampling', 'small-apex-report', 'small-apex-handler', 'small-apex-warm-restart', 'small-apex-process-id', 'small-apex-process-priority', 'small-apex-stop-self', 'small-apex-ready-peer', 'small-apex-timed-sleeper', 'small-apex-delayed-start', 'small-apex-periodic-start', 'small-apex-restart-delay', 'three-slot-' + arm_examples[0]]
  endif
  if (rp2350_qemu or get_option('rp2350_event_bench')) and scenarios.length() != 0
    scenarios += ['apex-event-' + arm_examples[0], 'apex-event-stop-' + arm_examples[0], 'apex-event-suspend-' + arm_examples[0], 'apex-event-suspend-expiry-' + arm_examples[0]]
  endif
  if (rp2350_qemu or get_option('rp2350_periodic_bench')) and scenarios.length() != 0
    scenarios += ['periodic-' + arm_examples[0]]
  endif
elif arm
  if ramses_output != '' or ocarina_output != '' or (spar_output != '' and not arm_aadl)
    error('Cortex-M4 supports only the STM32 Spar deployment')
  endif
  scenarios = get_option('pok_examples').length() == 0 ? arm_examples : []
  if arm_aadl and spar_example == 'stm32l475-schedule'
    scenarios = ['stm32l475-aadl-schedule']
  elif not arm_rtt and qemu_arm.found() and get_option('pok_examples').length() == 0
    scenarios += arm_fault_probes.keys() + ['stm32l475-fault-single', 'periodic-stm32l475-schedule', 'small-apex-report', 'small-apex-handler', 'small-apex-warm-restart', 'small-apex-process-id', 'small-apex-process-priority', 'small-apex-stop-self', 'small-apex-ready-peer', 'small-apex-timed-sleeper', 'small-apex-delayed-start', 'small-apex-periodic-start', 'small-apex-restart-delay', 'three-slot-stm32l475-schedule', 'apex-event-stm32l475-schedule', 'apex-event-stop-stm32l475-schedule', 'apex-event-suspend-stm32l475-schedule', 'apex-event-suspend-expiry-stm32l475-schedule']
  endif
endif
foreach schedule : arm_examples
  if scenarios.contains('apex-event-suspend-expiry-' + schedule)
    scenarios += ['apex-event-suspend-grant-' + schedule, 'apex-event-resume-pending-' + schedule]
  endif
endforeach
if scenarios.contains('small-apex-report') or ((rp2350 or riscv) and get_option('rp2350_event_bench'))
  scenarios += ['small-apex-event-broadcast', 'small-apex-event-reference']
endif
small_numeric_scenarios = ['small-apex-numeric']
if get_option('apex_error_fallback_probe')
  small_numeric_scenarios += ['small-apex-numeric-periodic',
    'small-apex-numeric-process-restart', 'small-apex-numeric-process-restart-periodic']
  if riscv
    small_numeric_scenarios += ['small-apex-numeric-resume', 'small-apex-numeric-resume-periodic']
  elif arm
    small_numeric_scenarios += ['small-apex-numeric-retry', 'small-apex-numeric-retry-periodic']
  endif
endif
if (arm or riscv) and scenarios.contains('small-apex-report')
  scenarios += small_numeric_scenarios + ['small-apex-queue-handler-send']
endif
if scenarios.contains('small-apex-report')
  scenarios += ['small-apex-semaphore', 'small-apex-semaphore-blocking', 'small-apex-semaphore-lifecycle', 'small-apex-semaphore-stop']
endif

if 'small-apex-report' in scenarios
  scenarios += ['small-apex-buffer', 'small-apex-blackboard', 'small-apex-blackboard-blocking', 'small-apex-blackboard-stop', 'small-apex-blackboard-suspend', 'small-apex-buffer-blocking', 'small-apex-buffer-full-send', 'small-apex-buffer-copy-waiter', 'small-apex-buffer-stop', 'small-apex-buffer-stop-grant', 'small-apex-buffer-sender-stop', 'small-apex-buffer-sender-stop-grant', 'small-apex-buffer-suspend', 'small-apex-buffer-sender-suspend']
endif

if (arm and scenarios.contains('stm32l475-schedule')) or (rp2350_qemu and (scenarios.contains('rp2350-schedule') or scenarios.contains('rp2350-riscv-schedule')))
  scenarios += ['yaml-framed-queue-probe', 'yaml-framed-queue-stop-probe', 'yaml-framed-queue-suspend-probe', 'yaml-framed-queue-periodic-peer-probe', 'yaml-framed-queue-sender-stop-probe', 'yaml-framed-queue-sender-suspend-probe', 'yaml-framed-queue-restart-probe', 'yaml-framed-queue-restart-populated-probe', 'yaml-framed-queue-deadline-probe', 'yaml-framed-queue-waiter-order-probe', 'yaml-framed-queue-receiver-priority-probe', 'yaml-framed-queue-receiver-priority-tie-probe', 'yaml-framed-queue-clear-grant-probe', 'yaml-framed-queue-stop-grant-probe', 'yaml-framed-queue-sender-order-probe', 'yaml-framed-queue-sender-priority-probe']
endif

if get_option('apex_module_clock_probe')
  scenarios += ['arinc653_module_clock']
endif

if get_option('apex_idle_probe') or get_option('apex_idle_worker_probe')
  scenarios += ['arinc653_idle']
endif

standalone_tests = {
  'standalone_events': ['examples/events', 'POK_EVENTS_EXAMPLE_SMOKE_TEST', 'I received a signal '],
  'standalone_mutexes': ['examples/mutexes', 'POK_MUTEX_EXAMPLE_SMOKE_TEST', '[mutex] '],
  'standalone_mutexes_timed': ['examples/mutexes-timed', 'POK_TIMED_MUTEX_EXAMPLE_SMOKE_TEST', '[mutex] '],
  'standalone_semaphores': ['examples/semaphores', 'POK_SEMAPHORES_EXAMPLE_SMOKE_TEST', 'P1T'],
}
local_middleware_tests = {
  'local_middleware_blackboard': 'middleware-blackboard',
  'local_middleware_buffer': 'middleware-buffer',
  'local_middleware_queueing': 'middleware-queueing',
  'apex_framed_queueing': 'middleware-queueing',
  'apex_framed_queueing_waiter_order': 'middleware-queueing',
  'apex_framed_queueing_receiver_priority': 'middleware-queueing',
  'apex_framed_queueing_receiver_priority_tie': 'middleware-queueing',
  'apex_framed_queueing_clear_grant': 'middleware-queueing',
  'apex_framed_queueing_stop_grant': 'middleware-queueing',
  'apex_framed_queueing_sender_order': 'middleware-queueing',
  'apex_framed_queueing_sender_priority': 'middleware-queueing',
  'apex_framed_queueing_stop': 'middleware-queueing',
  'apex_framed_queueing_suspend': 'middleware-queueing',
  'apex_framed_queueing_sender_stop': 'middleware-queueing',
  'apex_framed_queueing_sender_suspend': 'middleware-queueing',
  'local_middleware_queueing_timed': 'middleware-queueing-timed',
  'local_middleware_sampling': 'middleware-sampling',
}
example_directories = {}
foreach example : get_option('pok_examples')
  if small_partitions
    supported = arm_examples.contains(example) or (arm and not rp2350 and arm_labs.contains(example))
  else
    supported = not (arm_examples.contains(example) or arm_labs.contains(example) or example in ['rp2350-schedule', 'rp2350-riscv-schedule'])
  endif
  if not supported
    error('Example does not support this target: ' + example)
  endif
  if arm_labs.contains(example) and not arm_rtt
    error('The STM32L475 lab requires -Dstm32l475_console=rtt')
  endif
  if arm_labs.contains(example) and (spar_output == '' or spar_example != example)
    error('The STM32L475 lab requires Spar output from its AADL model; see examples/' + example + '/README.md')
  endif
  example_directories += {'example-' + example: 'examples' / example}
endforeach
error_fallback_scenarios = ['arinc653_error_fallback', 'arinc653_error_backlog', 'arinc653_error_backlog_overflow', 'arinc653_error_backlog_restart', 'arinc653_error_backlog_cold_restart', 'arinc653_error_create_normal',
  'arinc653_error_unread', 'arinc653_error_module_fallback',
  'arinc653_error_module_handler', 'arinc653_error_module_shutdown']
error_hm_restart_scenarios = ['arinc653_error_hm_restart', 'arinc653_error_hm_cold_restart']
error_fallback_scenarios += error_hm_restart_scenarios
faulted_scenarios = []
fault_retry_scenarios = ['arinc653_error_fault_retry', 'arinc653_error_fault_retry_aperiodic']
if get_option('apex_error_fallback_probe')
  scenarios += error_fallback_scenarios
  if not small_partitions
    faulted_scenarios = ['arinc653_error_faulted', 'arinc653_error_faulted_aperiodic'] + fault_retry_scenarios
    error_fallback_scenarios += faulted_scenarios
    scenarios += faulted_scenarios
  endif
endif

if 'arinc653_process' in scenarios
  scenarios += ['arinc653_process_start_overflow', 'arinc653_process_start_overflow_periodic']
endif

if 'small-apex-periodic-start' in scenarios
  scenarios += ['small-apex-start-overflow', 'small-apex-start-overflow-periodic']
endif

foreach scenario : scenarios + example_directories.keys()
  is_example = example_directories.has_key(scenario)
  local_middleware_key = is_example ? 'local_' + scenario.substring(8).replace('-', '_') : scenario
  local_middleware = local_middleware_tests.has_key(local_middleware_key)
  framed_clear_grant = scenario == 'apex_framed_queueing_clear_grant'
  framed_stop_grant = scenario == 'apex_framed_queueing_stop_grant'
  framed_sender_priority = scenario in ['apex_framed_queueing_sender_priority', 'yaml-framed-queue-sender-priority-probe']
  framed_sender_order = scenario == 'apex_framed_queueing_sender_order' or framed_sender_priority
  framed_receiver_priority = scenario.startswith('apex_framed_queueing_receiver_priority') or scenario.startswith('yaml-framed-queue-receiver-priority-')
  framed_priority_tie = scenario.endswith('_tie') or scenario.endswith('-tie-probe')
  framed_waiter_probe = scenario == 'apex_framed_queueing_waiter_order' or framed_receiver_priority or framed_clear_grant or framed_stop_grant or framed_sender_order
  cross_queue_fixture = (scenario in ['apex_framed_queueing', 'apex_framed_queueing_suspend', 'apex_framed_queueing_sender_suspend'] or framed_waiter_probe) and ((ppc and get_option('prep_apex_framed_queue')) or (sparc and get_option('leon3_apex_framed_queue')) or (arm and not rp2350))
  if local_middleware and cross_arch and not cross_queue_fixture
    error('Handwritten middleware examples require the x86/QEMU target')
  endif
  directory = example_directories.get(scenario, 'testsuite/unitary_tests' / scenario)
  is_standalone_test = standalone_tests.has_key(scenario)
  if scenario == 'arinc653_module_clock'
    directory = 'testsuite/unitary_tests/arinc653_module_clock'
  elif scenario == 'arinc653_time_rr'
    directory = 'testsuite/unitary_tests/arinc653_time'
  elif scenario.startswith('small-apex-start-overflow')
    directory = 'examples/small-apex-delayed-start'
  elif scenario in small_numeric_scenarios or (scenario in error_fallback_scenarios and small_partitions)
    directory = 'examples/small-apex-numeric'
  elif scenario.startswith('arinc653_process_start_overflow') or scenario in error_fallback_scenarios
    directory = 'testsuite/unitary_tests/arinc653_process'
  elif scenario == 'arinc653_buffer_reservations'
    directory = 'testsuite/unitary_tests/arinc653_buffer_lifecycle'
  elif is_standalone_test
    directory = standalone_tests[scenario][0]
  elif scenario in ['arinc653_errors', 'arinc653_errors_numeric', 'arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive']
    directory = 'examples/arinc653-errors'
  elif scenario in ['yaml-framed-queue-probe', 'yaml-framed-queue-stop-probe', 'yaml-framed-queue-suspend-probe', 'yaml-framed-queue-periodic-peer-probe', 'yaml-framed-queue-sender-stop-probe', 'yaml-framed-queue-sender-suspend-probe', 'yaml-framed-queue-restart-probe', 'yaml-framed-queue-restart-populated-probe', 'yaml-framed-queue-deadline-probe', 'yaml-framed-queue-waiter-order-probe', 'yaml-framed-queue-receiver-priority-probe', 'yaml-framed-queue-receiver-priority-tie-probe', 'yaml-framed-queue-clear-grant-probe', 'yaml-framed-queue-stop-grant-probe', 'yaml-framed-queue-sender-order-probe', 'yaml-framed-queue-sender-priority-probe']
    directory = 'examples/middleware-queueing/local_impl'
  elif scenario == 'stm32l475-fault-single'
    directory = 'examples/stm32l475-hello'
  elif scenario == 'stm32l475-aadl-schedule' or arm_fault_probes.has_key(scenario)
    directory = 'examples/stm32l475-schedule'
  elif small_partitions and scenario.startswith('periodic-')
    directory = 'examples' / scenario.substring(9)
  elif small_partitions and scenario.startswith('three-slot-')
    directory = 'examples' / scenario.substring(11)
  elif small_partitions and scenario.startswith('apex-event-suspend-expiry-')
    directory = 'examples' / scenario.substring(26)
  elif small_partitions and scenario.startswith('apex-event-resume-pending-')
    directory = 'examples' / scenario.substring(26)
  elif small_partitions and scenario.startswith('apex-event-suspend-grant-')
    directory = 'examples' / scenario.substring(25)
  elif small_partitions and scenario.startswith('apex-event-suspend-')
    directory = 'examples' / scenario.substring(19)
  elif small_partitions and scenario.startswith('apex-event-stop-')
    directory = 'examples' / scenario.substring(16)
  elif small_partitions and scenario.startswith('apex-event-')
    directory = 'examples' / scenario.substring(11)
  elif small_partitions and scenario == 'small-apex-event-reference'
    directory = 'testsuite/unitary_tests/arinc653_event_lifecycle'
  elif small_partitions and scenario != 'arinc653_idle'
    if scenario in ['small-apex-warm-restart', 'small-apex-queue-handler-send']
      directory = 'examples/small-apex-handler'
    else
      directory = 'examples' / (is_example ? scenario.substring(8) : scenario)
    if scenario in ['small-apex-periodic-start', 'small-apex-restart-delay']
      directory = 'examples/small-apex-delayed-start'
    endif
    if scenario == 'small-apex-semaphore-stop'
      directory = 'examples/small-apex-semaphore-lifecycle'
    endif
    if scenario in ['small-apex-blackboard-stop', 'small-apex-blackboard-suspend']
      directory = 'examples/small-apex-blackboard-blocking'
    endif
    if scenario in ['small-apex-buffer-stop', 'small-apex-buffer-stop-grant', 'small-apex-buffer-suspend']
      directory = 'examples/small-apex-buffer-blocking'
    elif scenario in ['small-apex-buffer-copy-waiter', 'small-apex-buffer-sender-stop', 'small-apex-buffer-sender-stop-grant', 'small-apex-buffer-sender-suspend']
      directory = 'examples/small-apex-buffer-full-send'
    endif
    endif
  elif sparc and scenario == 'sparc_hello'
    directory = 'testsuite/sparc/hello'
  elif ppc and scenario == 'ppc_hello'
    directory = 'testsuite/powerpc/hello'
  if scenario == 'mutex_ceiling'
    receiver_filter = ['[ceiling] ']
  endif
  elif scenario.startswith('smp_')
    directory = 'testsuite/multiprocessing_unitary_tests' / scenario.substring(4)
  endif
  extra_kernel = []
  extra_kernel_objects = []
  receiver_filter = []
  extra_kernel_args = []
  deployment_libs = []
  if local_middleware
    example = 'examples' / local_middleware_tests[local_middleware_key]
    local = example / 'local_impl'
    root = meson.project_source_root()
    framed = scenario.startswith('apex_framed_queueing')
    framed_sender = scenario.startswith('apex_framed_queueing_sender_') and not framed_sender_order
    framed_lifecycle = framed and not framed_sender and not framed_waiter_probe and scenario != 'apex_framed_queueing'
    local_ipc = local_middleware_key in ['local_middleware_blackboard', 'local_middleware_buffer']
    partitions = []
    foreach name : (local_ipc ? ['pr1'] : ['pr1', 'pr2'])
      part = local / name
      target = scenario + '-' + name
      header = files(part / 'deployment.h')
      args = compile_args + ['-include', root / part / 'deployment.h',
        '-DPOK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE=1']
      if not is_example
        args += ['-DPOK_NEEDS_SHUTDOWN=1', '-DPOK_LOCAL_MIDDLEWARE_SMOKE=1']
      endif
      if framed
        args += ['-DPOK_NEEDS_ARINC653_QUEUEING=1']
        if scenario == 'apex_framed_queueing'
          args += ['-DPOK_FRAMED_CLEAR_TEST=1']
        elif framed_sender_order
          args += ['-DPOK_FRAMED_SENDER_ORDER_TEST=1']
          if name == 'pr1' and not framed_sender_priority and get_option('apex_framed_sender_grant_deadline_probe')
            args += ['-DPOK_FRAMED_SENDER_GRANT_DEADLINE_TEST=1', '-DPOK_FRAMED_SENDER_TEST=1', '-DPOK_NEEDS_ARINC653_PROCESS=1']
          endif
          if framed_sender_priority
            args += ['-DPOK_FRAMED_SENDER_PRIORITY_TEST=1']
          endif
        elif framed_waiter_probe and name == 'pr2'
          args += ['-DPOK_FRAMED_WAITER_ORDER_TEST=1']
          if framed_receiver_priority
            args += ['-DPOK_FRAMED_RECEIVER_PRIORITY_TEST=1']
            if framed_priority_tie
              args += ['-DPOK_FRAMED_PRIORITY_TIE_TEST=1']
            endif
          endif
          if framed_clear_grant
            args += ['-DPOK_FRAMED_CLEAR_GRANT_TEST=1', '-DPOK_APEX_FRAMED_QUEUE_TEST=1', '-DPOK_NEEDS_ARINC653_PROCESS=1']
          elif framed_stop_grant
            args += ['-DPOK_FRAMED_STOP_GRANT_TEST=1', '-DPOK_APEX_FRAMED_QUEUE_TEST=1', '-DPOK_NEEDS_ARINC653_PROCESS=1']
          endif
        endif
        if cross_queue_fixture
          args += ['-DPOK_CONFIG_NEEDS_FUNC_MEMSET=1']
        endif
        if framed_sender and name == 'pr1'
          args += ['-DPOK_NEEDS_ARINC653_PROCESS=1', '-DPOK_FRAMED_SENDER_TEST=1']
          if scenario.endswith('_suspend')
            args += ['-DPOK_FRAMED_SENDER_SUSPEND_TEST=1']
          endif
        endif
        if framed_lifecycle and name == 'pr2'
          args += ['-DPOK_NEEDS_ARINC653_PROCESS=1', '-DPOK_APEX_FRAMED_QUEUE_TEST=1', '-DPOK_FRAMED_LIFECYCLE_TEST=1']
          args += [scenario.endswith('_stop') ? '-DPOK_FRAMED_STOP_TEST=1' : '-DPOK_FRAMED_SUSPEND_TEST=1']
        endif
      endif
      if scenario == 'local_middleware_sampling' and name == 'pr2'
        args += ['-DPOK_NEEDS_ARINC653_SAMPLING=1']
      endif
      lib = static_library(target + '-pok', libpok_c, header,
        include_directories: libpok_includes, c_args: args)
      sources = files(part / 'main.c', part / 'activity.c',
        part / 'subprograms.c')
      if name == 'pr1'
        sources += files(example / 'send.c')
      endif
      if local_ipc or name == 'pr2'
        sources += files(example / 'receive.c')
      endif
      if local_middleware_key == 'local_middleware_blackboard'
        sources += files(part / 'blackboards.c')
      elif local_middleware_key == 'local_middleware_buffer'
        sources += files(part / 'buffers.c')
      endif
      if framed
        sources = files(part / 'apex.c')
      endif
      local_link_args = link_args
      if small_partitions
        local_link_args = link_args + ['-Wl,--defsym=partition_slot=' + (name == 'pr1' ? '0' : '1'), '-Wl,-z,max-page-size=32']
      endif
      partitions += executable(target + '.elf', sources, header,
        include_directories: libpok_includes, c_args: args, link_with: lib,
        link_args: local_link_args + ['-T', ld_dir / 'partition.lds'], link_depends: partition_lds)
    endforeach

    kernel_header = files(local / 'kernel/deployment.h')
    if small_partitions and framed
      extra_kernel_args += ['-DPOK_CONFIG_ARM_SHUTDOWN_MASK=3']
    endif
    asm_header = files('kernel/include/core/processor-count.h')
    asm_args = ['-include', root / 'kernel/include/core/processor-count.h']
    kernel_args = ['-include', root / local / 'kernel/deployment.h'] + asm_args
    if not is_example
      kernel_args += ['-DPOK_NEEDS_SHUTDOWN=1', '-DPOK_LOCAL_MIDDLEWARE_SMOKE=1']
      expected = files(local / (framed ? 'apex-expected.txt' : 'expected.txt'))
      if framed_waiter_probe
        expected = files(local / (framed_clear_grant ? 'apex-clear-grant-expected.txt' : 'apex-waiter-order-expected.txt'))
        if framed_receiver_priority
          expected = files(local / (framed_priority_tie ? 'apex-receiver-priority-tie-expected.txt' : 'apex-receiver-priority-expected.txt'))
        elif framed_stop_grant
          expected = files(local / 'apex-stop-grant-expected.txt')
        elif framed_sender_order
          expected = files(local / (framed_sender_priority ? 'apex-sender-priority-expected.txt' : 'apex-sender-order-expected.txt'))
        endif
      endif
      receiver_filter = ['[local] ']
      if framed
        kernel_args += ['-DPOK_APEX_FRAMED_QUEUE_TEST=1']
        if framed_waiter_probe
          kernel_args += ['-DPOK_NEEDS_SCHED_FIFO=1', '-DPOK_CONFIG_PARTITIONS_SCHEDULER={POK_SCHED_FIFO,POK_SCHED_FIFO}']
        endif
        if framed_sender or framed_sender_order
          kernel_args += ['-DPOK_NEEDS_THREAD_ID=1', '-DPOK_FRAMED_SENDER_TEST=1']
        endif
        if framed_lifecycle or framed_stop_grant or framed_clear_grant
          kernel_args += ['-DPOK_NEEDS_THREAD_ID=1']
        endif
        if (ppc and (framed_stop_grant or scenario == 'apex_framed_queueing_suspend')) or ((ppc or sparc) and framed_clear_grant)
          kernel_args += ['-DPOK_FRAMED_LARGE_RECEIVER=1']
        endif
        if (ppc or sparc) and scenario == 'apex_framed_queueing_sender_order' and get_option('apex_framed_sender_grant_deadline_probe')
          kernel_args += ['-DPOK_FRAMED_LARGE_SENDER=1']
        endif
        if scenario == 'apex_framed_queueing_sender_suspend'
          kernel_args += ['-DPOK_FRAMED_SENDER_EXPIRY_WINDOW=1']
          if ppc or sparc
            kernel_args += ['-DPOK_FRAMED_LARGE_SENDER=1']
          endif
        endif
      endif
    endif
    if not local_ipc
      extra_kernel = files(local / 'kernel/ports.c')
    endif
  elif scenario == 'ramses_queueing'
    subdir('build-aux/ramses')
    receiver_filter = ['Receive value ']
  elif scenario == 'spar_data_arrays'
    subdir('build-aux/spar')
  elif scenario == ocarina_scenario
    subdir('build-aux/ocarina')
  else
    is_arm_lab = scenario in ['example-' + arm_lab, 'example-' + arm_ada_lab]
    generated_arm = scenario == 'stm32l475-aadl-schedule' or is_arm_lab
    config_name = scenario == 'arinc653_time_rr' ? 'config-rr.yaml' : 'config.yaml'
    if scenario == 'arinc653_buffer_reservations'
      config_name = 'config-reservations.yaml'
    endif
    if sparc and scenario in ['arinc653_errors', 'arinc653_errors_numeric', 'arinc653_time', 'arinc653_partition', 'arinc653_process', 'arinc653_process_start_overflow', 'arinc653_process_start_overflow_periodic', 'arinc653_error_fallback', 'arinc653_error_backlog', 'arinc653_error_backlog_overflow', 'arinc653_error_backlog_restart', 'arinc653_error_backlog_cold_restart', 'arinc653_error_create_normal', 'arinc653_error_unread', 'arinc653_error_hm_restart', 'arinc653_error_hm_cold_restart', 'arinc653_error_module_fallback', 'arinc653_error_module_handler', 'arinc653_error_module_shutdown', 'arinc653_error_faulted', 'arinc653_error_faulted_aperiodic', 'arinc653_error_fault_retry', 'arinc653_error_fault_retry_aperiodic', 'arinc653_sampling', 'arinc653_event_lifecycle', 'arinc653_resource_lifecycle']
      config_name = 'config-leon3.yaml'
    endif
    if ppc and scenario in ['arinc653_errors', 'arinc653_errors_numeric', 'arinc653_time', 'arinc653_partition', 'arinc653_process', 'arinc653_process_start_overflow', 'arinc653_process_start_overflow_periodic', 'arinc653_error_fallback', 'arinc653_error_backlog', 'arinc653_error_backlog_overflow', 'arinc653_error_backlog_restart', 'arinc653_error_backlog_cold_restart', 'arinc653_error_create_normal', 'arinc653_error_unread', 'arinc653_error_hm_restart', 'arinc653_error_hm_cold_restart', 'arinc653_error_module_fallback', 'arinc653_error_module_handler', 'arinc653_error_module_shutdown', 'arinc653_error_faulted', 'arinc653_error_faulted_aperiodic', 'arinc653_error_fault_retry', 'arinc653_error_fault_retry_aperiodic', 'arinc653_sampling', 'arinc653_event_lifecycle', 'arinc653_resource_lifecycle']
      config_name = 'config-prep.yaml'
    endif
    if scenario.startswith('arinc653_queue_restart')
      if ppc
        config_name = 'config-queue-prep.yaml'
      elif sparc
        config_name = 'config-queue-leon3.yaml'
      else
        config_name = 'config-queue.yaml'
      endif
    endif
    if scenario == 'arinc653_time_rr' and (ppc or sparc)
      config_name = ppc ? 'config-rr-prep.yaml' : 'config-rr-leon3.yaml'
    endif
    if scenario == 'small-apex-event-reference'
      config_name = 'config-stm32.yaml'
      if rp2350 or riscv
        config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
      endif
    endif
    if scenario == 'small-apex-event-broadcast' and (rp2350 or riscv)
      config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
    endif
    if scenario.startswith('three-slot-')
      config_name = 'config-three-slot.yaml'
    elif scenario.startswith('apex-event-suspend-expiry-') or scenario.startswith('apex-event-suspend-grant-') or scenario.startswith('apex-event-resume-pending-')
      config_name = 'config-apex-event-expiry.yaml'
    elif scenario.startswith('apex-event-')
      config_name = 'config-apex-event.yaml'
    endif
    if scenario in ['arinc653_idle', 'arinc653_module_clock']
      if ppc
        config_name = 'config-prep.yaml'
      elif sparc
        config_name = 'config-leon3.yaml'
      elif riscv
        config_name = 'config-hazard3.yaml'
      elif rp2350
        config_name = 'config-pico.yaml'
      elif arm
        config_name = 'config-stm.yaml'
      endif
      if scenario == 'arinc653_idle' and small_partitions and get_option('apex_idle_worker_probe')
        config_name = config_name.substring(0, -5) + '-worker.yaml'
      endif
    endif
    if scenario in (small_numeric_scenarios + error_fallback_scenarios) and (rp2350 or riscv)
      config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
    endif
    if scenario in ['small-apex-report', 'small-apex-handler', 'small-apex-warm-restart', 'small-apex-process-id', 'small-apex-process-priority', 'small-apex-stop-self', 'small-apex-ready-peer', 'small-apex-timed-sleeper', 'small-apex-delayed-start', 'small-apex-periodic-start', 'small-apex-restart-delay', 'small-apex-semaphore', 'small-apex-semaphore-blocking', 'small-apex-semaphore-lifecycle', 'small-apex-semaphore-stop'] and (rp2350 or riscv)
      config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
    endif
    if scenario.startswith('small-apex-start-overflow') and (rp2350 or riscv)
      config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
    endif
    if scenario == 'small-apex-periodic-start' or scenario.endswith('start-overflow-periodic')
      config_name = config_name.substring(0, -5) + '-periodic.yaml'
    endif
    if scenario in ['small-apex-buffer', 'small-apex-buffer-blocking', 'small-apex-buffer-full-send', 'small-apex-buffer-copy-waiter', 'small-apex-buffer-stop', 'small-apex-buffer-stop-grant', 'small-apex-buffer-sender-stop', 'small-apex-buffer-sender-stop-grant', 'small-apex-buffer-suspend', 'small-apex-buffer-sender-suspend'] and (rp2350 or riscv)
      config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
    endif
    if scenario == 'small-apex-buffer-copy-waiter'
      config_name = config_name.substring(0, -5) + '-copy-waiter.yaml'
    endif
    if scenario in ['small-apex-blackboard', 'small-apex-blackboard-blocking', 'small-apex-blackboard-stop', 'small-apex-blackboard-suspend'] and (rp2350 or riscv)
      config_name = riscv ? 'config-hazard3.yaml' : 'config-pico.yaml'
    endif
    if scenario in ['yaml-framed-queue-sender-order-probe', 'yaml-framed-queue-sender-priority-probe']
      config_name = riscv ? 'config-sender-order-hazard3.yaml' : 'config-sender-order.yaml'
      if rp2350
        config_name = 'config-sender-order-pico.yaml'
      endif
    elif scenario in ['yaml-framed-queue-clear-grant-probe', 'yaml-framed-queue-stop-grant-probe', 'yaml-framed-queue-sender-order-probe', 'yaml-framed-queue-sender-priority-probe']
      config_name = riscv ? 'config-clear-grant-hazard3.yaml' : 'config-clear-grant.yaml'
      if rp2350
        config_name = 'config-clear-grant-pico.yaml'
      endif
    elif scenario.startswith('yaml-framed-queue-sender-')
      if riscv
        config_name = 'config-sender-hazard3.yaml'
      else
        config_name = rp2350 ? 'config-sender-pico.yaml' : 'config-sender.yaml'
      endif
    elif riscv and scenario.startswith('yaml-framed-queue-')
      config_name = 'config-hazard3.yaml'
    elif rp2350 and scenario.startswith('yaml-framed-queue-')
      config_name = 'config-pico.yaml'
    endif
    if scenario == 'small-apex-queue-handler-send'
      if riscv
        config_name = 'config-hazard3-send.yaml'
      elif rp2350
        config_name = 'config-pico-send.yaml'
      else
        config_name = 'config-send.yaml'
      endif
    endif
    if scenario == 'arinc653_error_module_fallback'
      config_name = config_name.substring(0, -5) + '-hm-module.yaml'
    endif
    config = files((generated_arm ? spar_output : directory) / config_name)
    # configure_file tracks config and the generator, and leaves unchanged outputs intact.
    # The header configure_file calls below register the YAML and generator
    # as reconfiguration dependencies even if only the source manifest changes.
    manifest = run_command(python, gen_deployment, '--meson-manifest', config, check: true).stdout()
    if small_partitions
      stack_budgets = run_command(python, gen_deployment, '--meson-stack-budgets', config, check: true).stdout().strip().split(' ')
    endif
    kernel_header = configure_file(input: config, output: scenario + '-kernel.h',
      command: [python, gen_deployment, '--header', '@INPUT@', 'kernel'], capture: true)
    asm_header = configure_file(input: config, output: scenario + '-asm.h',
      command: [python, gen_deployment, '--header', '@INPUT@', 'asm'], capture: true)
    partitions = []
    slot = 0
    partition_source_dir = riscv ? 'examples/rp2350-schedule' : directory
    if scenario in ['arinc653_idle', 'arinc653_module_clock'] or scenario.startswith('yaml-framed-queue-')
      partition_source_dir = directory
    endif
    if scenario in (['small-apex-event-broadcast', 'small-apex-event-reference', 'small-apex-queue-handler-send'] + small_numeric_scenarios)
      partition_source_dir = directory
    endif
    if scenario in ['rp2350-sampling', 'rp2350-riscv-sampling']
      partition_source_dir = 'examples/stm32l475-schedule'
    endif
    if scenario in ['small-apex-report', 'small-apex-handler', 'small-apex-warm-restart', 'small-apex-process-id', 'small-apex-process-priority', 'small-apex-stop-self', 'small-apex-ready-peer', 'small-apex-timed-sleeper', 'small-apex-delayed-start', 'small-apex-periodic-start', 'small-apex-restart-delay', 'small-apex-semaphore', 'small-apex-semaphore-blocking', 'small-apex-semaphore-lifecycle', 'small-apex-semaphore-stop']
      partition_source_dir = directory
    endif
    if scenario in ['small-apex-buffer', 'small-apex-buffer-blocking', 'small-apex-buffer-full-send', 'small-apex-buffer-copy-waiter', 'small-apex-buffer-stop', 'small-apex-buffer-stop-grant', 'small-apex-buffer-sender-stop', 'small-apex-buffer-sender-stop-grant', 'small-apex-buffer-suspend', 'small-apex-buffer-sender-suspend']
      partition_source_dir = directory
    endif
    if scenario in ['small-apex-blackboard', 'small-apex-blackboard-blocking', 'small-apex-blackboard-stop', 'small-apex-blackboard-suspend']
      partition_source_dir = directory
    endif
    foreach line : manifest.strip().split('\n')
      fields = line.split()
      name = fields[0]
      target = scenario + '-' + name
      header = configure_file(input: config, output: target + '.h',
        command: [python, gen_deployment, '--header', '@INPUT@', name], capture: true)
      args = compile_args + ['-include', (meson.current_build_dir() / (target + '.h'))]
      if scenario in ['yaml-framed-queue-probe', 'yaml-framed-queue-stop-probe', 'yaml-framed-queue-suspend-probe', 'yaml-framed-queue-periodic-peer-probe', 'yaml-framed-queue-sender-stop-probe', 'yaml-framed-queue-sender-suspend-probe', 'yaml-framed-queue-restart-probe', 'yaml-framed-queue-restart-populated-probe', 'yaml-framed-queue-deadline-probe', 'yaml-framed-queue-waiter-order-probe', 'yaml-framed-queue-receiver-priority-probe', 'yaml-framed-queue-receiver-priority-tie-probe', 'yaml-framed-queue-clear-grant-probe', 'yaml-framed-queue-stop-grant-probe', 'yaml-framed-queue-sender-order-probe', 'yaml-framed-queue-sender-priority-probe']
        args += ['-DPOK_LOCAL_MIDDLEWARE_SMOKE=1', '-DPOK_YAML_FRAMED_STARTUP=1']
        if scenario == 'yaml-framed-queue-probe'
          args += ['-DPOK_FRAMED_CLEAR_TEST=1']
        elif scenario in ['yaml-framed-queue-sender-order-probe', 'yaml-framed-queue-sender-priority-probe']
          args += ['-DPOK_FRAMED_SENDER_ORDER_TEST=1']
          if name == 'pr1' and not framed_sender_priority and get_option('apex_framed_sender_grant_deadline_probe')
            args += ['-DPOK_FRAMED_SENDER_GRANT_DEADLINE_TEST=1', '-DPOK_FRAMED_SENDER_TEST=1', '-DPOK_NEEDS_ARINC653_PROCESS=1']
          endif
          if framed_sender_priority
            args += ['-DPOK_FRAMED_SENDER_PRIORITY_TEST=1']
          endif
        elif scenario == 'yaml-framed-queue-stop-grant-probe' and name == 'pr2'
          args += ['-DPOK_FRAMED_WAITER_ORDER_TEST=1', '-DPOK_FRAMED_STOP_GRANT_TEST=1']
        elif scenario == 'yaml-framed-queue-clear-grant-probe' and name == 'pr2'
          args += ['-DPOK_FRAMED_WAITER_ORDER_TEST=1', '-DPOK_FRAMED_CLEAR_GRANT_TEST=1']
        elif (scenario == 'yaml-framed-queue-waiter-order-probe' or framed_receiver_priority) and name == 'pr2'
          args += ['-DPOK_FRAMED_WAITER_ORDER_TEST=1']
          if framed_receiver_priority
            args += ['-DPOK_FRAMED_RECEIVER_PRIORITY_TEST=1']
            if framed_priority_tie
              args += ['-DPOK_FRAMED_PRIORITY_TIE_TEST=1']
            endif
          endif
        elif scenario == 'yaml-framed-queue-deadline-probe'
          args += ['-DPOK_FRAMED_DEADLINE_TEST=1']
        elif scenario.startswith('yaml-framed-queue-restart-')
          args += ['-DPOK_FRAMED_RESTART_TEST=1']
          if scenario == 'yaml-framed-queue-restart-populated-probe'
            args += ['-DPOK_FRAMED_RESTART_POPULATED=1']
          endif
        elif scenario == 'yaml-framed-queue-stop-probe' and name == 'pr2'
          args += ['-DPOK_FRAMED_LIFECYCLE_TEST=1', '-DPOK_FRAMED_STOP_TEST=1']
        elif scenario == 'yaml-framed-queue-suspend-probe' and name == 'pr2'
          args += ['-DPOK_FRAMED_LIFECYCLE_TEST=1', '-DPOK_FRAMED_SUSPEND_TEST=1']
        elif scenario == 'yaml-framed-queue-periodic-peer-probe' and name == 'pr2'
          args += ['-DPOK_FRAMED_LIFECYCLE_TEST=1', '-DPOK_FRAMED_SUSPEND_TEST=1', '-DPOK_FRAMED_PERIODIC_PEER_TEST=1']
        elif scenario.startswith('yaml-framed-queue-sender-') and name == 'pr1'
          args += ['-DPOK_FRAMED_SENDER_TEST=1']
          if scenario == 'yaml-framed-queue-sender-suspend-probe'
            args += ['-DPOK_FRAMED_SENDER_SUSPEND_TEST=1']
          endif
        endif
      endif
      if scenario == 'small-apex-semaphore-stop'
        args += ['-DPOK_APEX_SEM_STOP_TEST=1']
      endif
      if scenario == 'small-apex-blackboard-stop'
        args += ['-DPOK_APEX_BLACKBOARD_STOP_TEST=1']
      elif scenario == 'small-apex-blackboard-suspend'
        args += ['-DPOK_APEX_BLACKBOARD_SUSPEND_TEST=1']
      endif
      if scenario in ['small-apex-buffer-stop-grant', 'small-apex-buffer-sender-stop-grant']
        args += ['-DPOK_APEX_BUFFER_STOP_GRANT_PROBE=1']
      endif
      if scenario in ['small-apex-buffer-stop', 'small-apex-buffer-stop-grant']
        args += ['-DPOK_APEX_BUFFER_STOP_TEST=1']
      elif scenario in ['small-apex-buffer-copy-waiter', 'small-apex-buffer-sender-stop', 'small-apex-buffer-sender-stop-grant']
        args += ['-DPOK_APEX_BUFFER_SENDER_STOP_TEST=1']
      elif scenario in ['small-apex-buffer-suspend', 'small-apex-buffer-sender-suspend']
        args += ['-DPOK_APEX_BUFFER_SUSPEND_TEST=1']
      endif
      if scenario.startswith('apex-event-stop-')
        args += ['-DPOK_APEX_EVENT_STOP_TEST=1']
      elif scenario.startswith('apex-event-suspend-expiry-')
        args += ['-DPOK_APEX_EVENT_SUSPEND_TEST=1', '-DPOK_APEX_EVENT_SUSPEND_EXPIRY_TEST=1']
      elif scenario.startswith('apex-event-resume-pending-')
        args += ['-DPOK_APEX_EVENT_SUSPEND_TEST=1', '-DPOK_APEX_EVENT_SUSPEND_EXPIRY_TEST=1', '-DPOK_APEX_EVENT_RESUME_PENDING_TEST=1']
      elif scenario.startswith('apex-event-suspend-grant-')
        args += ['-DPOK_APEX_EVENT_SUSPEND_TEST=1', '-DPOK_APEX_EVENT_SUSPEND_EXPIRY_TEST=1', '-DPOK_APEX_EVENT_SUSPEND_GRANT_TEST=1']
      elif scenario.startswith('apex-event-suspend-')
        args += ['-DPOK_APEX_EVENT_SUSPEND_TEST=1']
      endif
      if scenario in (['small-apex-warm-restart'] + small_numeric_scenarios)
        args += ['-DPOK_APEX_WARM_RESTART_TEST=1']
        if scenario.endswith('-periodic')
          args += ['-DPOK_APEX_NUMERIC_PERIODIC_PROBE=1']
        endif
        if scenario.startswith('small-apex-numeric-resume')
          args += ['-DPOK_APEX_NUMERIC_RESUME_PROBE=1']
        endif
        if scenario.startswith('small-apex-numeric-retry')
          args += ['-DPOK_APEX_NUMERIC_RETRY_PROBE=1']
        endif
        if scenario.startswith('small-apex-numeric-process-restart')
          args += ['-DPOK_APEX_NUMERIC_PROCESS_RESTART_PROBE=1']
        endif
        if scenario == 'small-apex-numeric' and get_option('apex_cold_restart_probe')
          args += ['-DPOK_APEX_COLD_RESTART_PROBE=1']
        endif
      endif
      if scenario == 'arinc653_resource_lifecycle' and name == 'pr1'
        args += ['-DPOK_NEEDS_ARINC653_SEMAPHORE=1', '-DPOK_CONFIG_ARINC653_NB_SEMAPHORES=4']
      elif scenario == 'standalone_semaphores' and name == 'pr1'
        args += ['-DPOK_NEEDS_ARINC653_SEMAPHORE=1', '-DPOK_CONFIG_ARINC653_NB_SEMAPHORES=1']
      endif
      if scenario == 'arinc653_blackboard_lifecycle' and name == 'pr1'
        args += ['-DPOK_NEEDS_MIDDLEWARE=1', '-DPOK_NEEDS_BLACKBOARDS=1', '-DPOK_NEEDS_ARINC653_BLACKBOARD=1',
          '-DPOK_CONFIG_NB_BLACKBOARDS=3', '-DPOK_CONFIG_BLACKBOARDS_SIZE=32', '-DPOK_CONFIG_NB_BUFFERS=1']
      endif
      if is_standalone_test
        args += ['-DPOK_NEEDS_SHUTDOWN=1']
      endif
      if scenario in ['arinc653_event_lifecycle', 'small-apex-event-reference']
        args += ['-DPOK_NEEDS_ARINC653_EVENT=1', '-DPOK_CONFIG_ARINC653_NB_EVENTS=2']
      elif scenario in ['standalone_events', 'small-apex-event-broadcast', 'mutex_ceiling'] or (scenario.startswith('apex-event-') and (name == 'pr1' or rp2350 or riscv))
        args += ['-DPOK_NEEDS_ARINC653_EVENT=1', '-DPOK_CONFIG_ARINC653_NB_EVENTS=1']
      endif
      if (scenario in ['arinc653_errors', 'arinc653_errors_numeric'] and name == 'receiver') or (scenario in ['small-apex-handler', 'small-apex-warm-restart'] and name == 'pr1')
        args += ['-DPOK_NEEDS_ARINC653_EVENT=1', '-DPOK_CONFIG_ARINC653_NB_EVENTS=1']
      endif
      if scenario == 'mutex_ceiling'
        args += ['-DPOK_NEEDS_ARINC653_QUEUEING=1']
      endif
      if scenario.startswith('arinc653_queue_restart')
        args += ['-DPOK_NEEDS_ARINC653_QUEUEING=1']
        if scenario == 'arinc653_queue_restart_grant'
          args += ['-DPOK_QUEUE_RESTART_GRANT=1']
        elif scenario == 'arinc653_queue_restart_init_send'
          args += ['-DPOK_QUEUE_INIT_SEND_TEST=1']
        elif scenario == 'arinc653_queue_restart_handler_send'
          args += ['-DPOK_QUEUE_HANDLER_SEND_TEST=1']
        elif scenario == 'arinc653_queue_restart_handler_receive'
          args += ['-DPOK_QUEUE_HANDLER_RECEIVE_TEST=1']
        endif
      endif
      if scenario == 'arinc653_buffer_reservations' and get_option('apex_buffer_stop_before_copy_probe')
        args += ['-DPOK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE=1']
      endif
      if scenario == 'arinc653_buffer_reservations' and get_option('apex_buffer_stop_after_publish_probe')
        if get_option('apex_buffer_stop_before_copy_probe')
          error('Select only one buffer STOP probe')
        endif
        args += ['-DPOK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE=1']
      endif
      if scenario == 'arinc653_buffer_reservations' and (get_option('apex_buffer_stop_before_publish_probe') or get_option('apex_buffer_stop_before_staging_probe'))
        if get_option('apex_buffer_stop_before_copy_probe') or get_option('apex_buffer_stop_after_publish_probe')
          error('Select only one buffer STOP probe')
        endif
        args += ['-DPOK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE=1']
        if get_option('apex_buffer_stop_before_staging_probe')
          if get_option('apex_buffer_stop_before_publish_probe')
            error('Select only one buffer STOP probe')
          endif
          args += ['-DPOK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE=1']
        endif
      endif
      if scenario == 'small-apex-buffer-copy-waiter'
        args += ['-DPOK_APEX_BUFFER_COPY_WAITER_PROBE=1', '-DPOK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE=1', '-DPOK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE=1']
      endif
      if scenario == 'arinc653_buffer_reservations' and (get_option('apex_buffer_copy_waiter_probe') or get_option('apex_buffer_stop_while_copy_waiting_probe'))
        if get_option('apex_buffer_stop_before_copy_probe') or get_option('apex_buffer_stop_after_publish_probe') or get_option('apex_buffer_stop_before_publish_probe') or get_option('apex_buffer_stop_before_staging_probe')
          error('Select only one buffer probe')
        endif
        args += ['-DPOK_APEX_BUFFER_COPY_WAITER_PROBE=1']
        if get_option('apex_buffer_stop_while_copy_waiting_probe')
          if get_option('apex_buffer_copy_waiter_probe')
            error('Select only one buffer probe')
          endif
          args += ['-DPOK_APEX_BUFFER_STOP_WHILE_COPY_WAITING_PROBE=1']
        endif
      endif
      if scenario.startswith('arinc653_process_start_overflow') or scenario.startswith('small-apex-start-overflow')
        args += ['-DPOK_NEEDS_ARINC653_PARTITION=1']
        if scenario in ['arinc653_process_start_overflow_periodic', 'small-apex-start-overflow-periodic']
          args += ['-DPOK_APEX_PERIODIC_START_OVERFLOW=1']
        endif
      endif
      if scenario in error_fallback_scenarios
        args += ['-DPOK_NEEDS_ARINC653_ERROR=1']
        if scenario in ['arinc653_error_backlog', 'arinc653_error_backlog_overflow', 'arinc653_error_backlog_restart', 'arinc653_error_backlog_cold_restart']
          args += ['-DPOK_APEX_ERROR_BACKLOG_PROBE=1']
          if scenario != 'arinc653_error_backlog'
            args += ['-DPOK_APEX_ERROR_BACKLOG_OVERFLOW_PROBE=1']
          endif
          if scenario.endswith('_restart')
            args += ['-DPOK_APEX_ERROR_BACKLOG_RESTART_PROBE=1']
          endif
          if scenario == 'arinc653_error_backlog_cold_restart'
            args += ['-DPOK_APEX_ERROR_BACKLOG_COLD_RESTART_PROBE=1']
          endif
        elif scenario in ['arinc653_error_module_fallback', 'arinc653_error_module_shutdown']
          args += ['-DPOK_APEX_ERROR_MODULE_PROBE=1']
          if scenario == 'arinc653_error_module_shutdown'
            args += ['-DPOK_APEX_ERROR_MODULE_SHUTDOWN_PROBE=1']
          endif
        elif scenario in faulted_scenarios
          args += ['-DPOK_APEX_ERROR_FAULTED_PROBE=1']
          if scenario.endswith('_aperiodic')
            args += ['-DPOK_APEX_ERROR_FAULTED_APERIODIC_PROBE=1']
          endif
          if scenario in fault_retry_scenarios
            args += ['-DPOK_APEX_ERROR_FAULT_RETRY_PROBE=1']
          endif
        elif scenario == 'arinc653_error_unread'
          args += ['-DPOK_APEX_ERROR_UNREAD_PROBE=1']
        elif scenario in error_hm_restart_scenarios
          args += ['-DPOK_APEX_ERROR_HM_RESTART_PROBE=1']
          if scenario == 'arinc653_error_hm_cold_restart'
            args += ['-DPOK_APEX_ERROR_HM_COLD_RESTART_PROBE=1']
          endif
        endif
      endif
      lib = static_library(target + '-pok', libpok_c, header,
        include_directories: libpok_includes, c_args: args)
      sources = []
      partition_objects = []
      foreach i : range(1, fields.length())
        if scenario.startswith('small-apex-start-overflow')
          input = files('testsuite/unitary_tests/arinc653_process/pr1/startup-overflow.c')
        else
          input = files(partition_source_dir / name / fields[i])
        endif
        if fields[i].endswith('.adb')
          if not arm
            error('Ada manifest sources are currently supported only on STM32')
          endif
          ada_cc = find_program(get_option('stm32_ada_compiler'))
          stem = fields[i].substring(0, -4)
          spec = directory / name / (stem + '.ads')
          ada_args = []
          ada_deps = fs.is_file(spec) ? files(spec) : []
          if scenario == 'example-' + arm_ada_lab
            ada_args += ['-I' + meson.project_source_root() / directory]
            ada_deps += files(directory / 'lab_apex.ads')
          endif
          ada_object = custom_target(target + '-' + fields[i],
            input: input, output: target + '-' + stem + '.o',
            depend_files: ada_deps,
            command: [python, files('build-aux/compile-stm32-ada.py'),
              '@INPUT@', '@OUTPUT@', ada_cc] + arm_cpu + ada_args + ['-c', '-O1', '-gnat2022',
              '-ffunction-sections', '-fdata-sections', '-fno-stack-protector', '-fno-pie'])
          partition_objects += [ada_object]
        else
          sources += input
        endif
      endforeach
      if scenario.startswith('arinc653_process_start_overflow')
        sources = files(directory / name / 'startup-overflow.c')
      elif scenario in error_fallback_scenarios
        sources = files('testsuite/unitary_tests/arinc653_process/pr1' /
          (scenario in (['arinc653_error_create_normal', 'arinc653_error_module_fallback', 'arinc653_error_module_shutdown'] + error_hm_restart_scenarios) ? 'error-create-normal.c' : 'error-fallback.c'))
      endif
      # Legacy Make invoked the compiler from the partition directory, so
      # diagnostics using __FILE__ (notably assert) printed just the filename.
      source_dir = meson.project_source_root() / directory / name
      relative_dir = fs.relative_to(source_dir, meson.current_build_dir())
      source_args = args + ['-fmacro-prefix-map=' + relative_dir + '/=',
        '-fmacro-prefix-map=' + source_dir + '/=']
      if is_standalone_test
        source_args += ['-D' + standalone_tests[scenario][1] + '=1']
      endif
  if scenario == 'mutex_ceiling'
    receiver_filter = ['[ceiling] ']
  endif
      if scenario.startswith('smp_')
        source_args += ['-DPOK_SMP_SMOKE=1', '-DAFFINITY_1=1', '-DAFFINITY_2=2']
      endif
      if scenario == 'arinc653_idle' and get_option('apex_idle_worker_probe')
        source_args += ['-DPOK_APEX_IDLE_WORKER_PROBE=1']
      endif
      if scenario == 'small-apex-event-reference'
        source_args += ['-DPOK_SMALL_EVENT_REFERENCE=1']
      endif
      if scenario == 'arinc653_errors' and name == 'receiver' and get_option('apex_cold_restart_probe')
        source_args += ['-DPOK_APEX_COLD_RESTART_PROBE=1']
      endif
      if scenario == 'arinc653_errors_numeric'
        source_args += [ppc ? '-DPOK_PREP_NUMERIC_RECOVERY' : '-DPOK_LEON3_NUMERIC_RECOVERY']
      endif
      if scenario.startswith('periodic-')
        source_args += ['-DPOK_SMALL_PERIODIC_TEST=1']
      endif
      if scenario == 'small-apex-periodic-start'
        source_args += ['-DPOK_APEX_PERIODIC_START_TEST=1']
      elif scenario == 'small-apex-restart-delay'
        source_args += ['-DPOK_APEX_RESTART_DELAY_TEST=1']
      endif
      if scenario.startswith('three-slot-') and name == 'pr1'
        source_args += ['-DPOK_SMALL_THREE_SLOT_TEST=1']
      elif scenario.startswith('apex-event-') and (name == 'pr1' or rp2350 or riscv)
        source_args += ['-DPOK_SMALL_EVENT_TEST=1']
      endif
      if scenario == 'arinc653_sampling' and get_option('apex_sampling_expiry_probe')
        source_args += ['-DPOK_APEX_SAMPLING_EXPIRY_PROBE=1']
      endif
      if scenario == 'stm32l475-aadl-schedule'
        source_args += ['-DPOK_AADL_SCHEDULE_TEST']
        if name == 'pr1' and fields.contains('sampling_test.c')
          source_args += ['-DPOK_SAMPLING_SOURCE_FIRST_TEST=1']
        endif
      endif
      if scenario == 'stm32l475-fault-single'
        source_args += ['-DPOK_RESTART_TEST']
      endif
      if arm_fault_probes.has_key(scenario)
        source_args += ['-DPOK_RESTART_TEST']
        if name == 'pr2'
          source_args += ['-DPOK_MPU_PROBE_' + arm_fault_probes[scenario]]
        endif
      endif
      partition_link_args = link_args
      if small_partitions
        partition_link_args += ['-Wl,--defsym=partition_slot=' + slot.to_string(),
          '-Wl,--defsym=partition_stack_budget=' + stack_budgets[slot],
          '-Wl,-z,max-page-size=32']
        slot += 1
      endif
      partition = executable(target + '.elf', sources, header, objects: partition_objects,
        include_directories: libpok_includes, c_args: source_args, link_with: lib,
        link_args: partition_link_args + ['-T', ld_dir / 'partition.lds'], link_depends: partition_lds)
      if small_partitions
        partitions += custom_target(target + '-packable', input: partition,
          output: target + '-packable.elf',
          command: [objcopy, '--strip-debug', '@INPUT@', '@OUTPUT@'])
      else
        partitions += partition
      endif
    endforeach

    if scenario in ['arinc653_idle', 'sched_fifo', 'arinc653_process', 'standalone_events', 'local_middleware_buffer']
      extra_kernel_args += ['-DPOK_NEEDS_GETTICK=1']
    endif
    if scenario in ['arinc653_sampling', 'arinc653_errors', 'arinc653_errors_numeric', 'arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive']
      extra_kernel = files(directory / 'ports.c')
      extra_kernel_args = ['-include', meson.project_source_root() / directory / 'ports.h']
      if scenario == 'arinc653_sampling' and get_option('apex_sampling_expiry_probe')
        extra_kernel_args += ['-DPOK_NEEDS_GETTICK=1']
      endif
    endif
    if scenario in ['arinc653_errors', 'arinc653_errors_numeric', 'arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive']
      receiver_filter = ['[hm] ']
    endif
    if scenario.startswith('arinc653_process_start_overflow') or scenario.startswith('small-apex-start-overflow')
      extra_kernel = files('testsuite/unitary_tests/arinc653_process/startup-overflow-hm.c')
      extra_kernel_args += ['-DPOK_USE_GENERATED_PARTITION_ERROR_HANDLER=1', '-DPOK_NEEDS_GETTICK=1']
      receiver_filter = ['[apex-start-overflow] ']
    endif
    if scenario in error_fallback_scenarios
      extra_kernel = files('testsuite/unitary_tests/arinc653_process/error-fallback-hm.c')
      extra_kernel_args += ['-DPOK_USE_GENERATED_PARTITION_ERROR_HANDLER=1']
      if scenario in ['arinc653_error_backlog', 'arinc653_error_backlog_overflow', 'arinc653_error_backlog_restart', 'arinc653_error_backlog_cold_restart']
        extra_kernel_args += ['-DPOK_APEX_ERROR_BACKLOG_PROBE=1']
        if scenario != 'arinc653_error_backlog'
          extra_kernel_args += ['-DPOK_APEX_ERROR_BACKLOG_OVERFLOW_PROBE=1']
        endif
        if scenario.endswith('_restart')
          extra_kernel_args += ['-DPOK_APEX_ERROR_BACKLOG_RESTART_PROBE=1']
        endif
        if scenario == 'arinc653_error_backlog_cold_restart'
          extra_kernel_args += ['-DPOK_APEX_ERROR_BACKLOG_COLD_RESTART_PROBE=1']
        endif
      elif scenario in ['arinc653_error_module_fallback', 'arinc653_error_module_shutdown']
        extra_kernel_args += ['-DPOK_APEX_ERROR_MODULE_PROBE=1']
        if scenario == 'arinc653_error_module_shutdown'
          extra_kernel_args += ['-DPOK_APEX_ERROR_MODULE_SHUTDOWN_PROBE=1', '-DPOK_NEEDS_SHUTDOWN=1']
        endif
      elif scenario == 'arinc653_error_module_handler'
        extra_kernel_args += ['-DPOK_APEX_ERROR_MODULE_HANDLER_PROBE=1']
      elif scenario in error_hm_restart_scenarios
        extra_kernel_args += ['-DPOK_APEX_ERROR_HM_RESTART_PROBE=1']
        if scenario == 'arinc653_error_hm_cold_restart'
          extra_kernel_args += ['-DPOK_APEX_ERROR_HM_COLD_RESTART_PROBE=1']
        endif
      endif
      receiver_filter = ['[apex-error-fallback] ']
    endif
    if scenario == 'arinc653_partition'
      receiver_filter = ['[apex-mode] ']
    endif
    if scenario in ['arinc653_process', 'arinc653_resource_lifecycle', 'arinc653_event_lifecycle', 'arinc653_buffer_lifecycle', 'arinc653_buffer_reservations']
      receiver_filter = ['[apex-process] ']
    endif
    if scenario in ['arinc653_time', 'arinc653_time_rr']
      receiver_filter = ['[apex-time] ']
    endif
    kernel_args = ['-include', meson.current_build_dir() / (scenario + '-kernel.h')]
    if scenario == 'mutex_ceiling'
      extra_kernel = files(directory / 'ports.c')
      kernel_args += ['-DPOK_NEEDS_GETTICK=1']
      extra_kernel_args += ['-include', meson.project_source_root() / directory / 'ports.h']
    endif
    if scenario.startswith('arinc653_queue_restart')
      kernel_args += ['-DPOK_NEEDS_GETTICK=1']
      if scenario == 'arinc653_queue_restart_handler_send'
        kernel_args += ['-DPOK_QUEUE_HANDLER_SEND_TEST=1']
      endif
      if scenario in ['arinc653_queue_restart_grant', 'arinc653_queue_restart_handler_receive']
        kernel_args += ['-DPOK_NEEDS_THREAD_SLEEP=1']
      endif
    endif
    if scenario == 'arinc653_blackboard_lifecycle'
      receiver_filter = ['[apex-process] ']
      kernel_args += ['-DPOK_NEEDS_GETTICK=1']
    endif
    asm_args = ['-include', meson.current_build_dir() / (scenario + '-asm.h')]
    if is_arm_lab
      board_dir = 'examples' / arm_lab
      if scenario == 'example-' + arm_ada_lab
        ada_cc = find_program(get_option('stm32_ada_compiler'))
        board = custom_target('stm32l475-ada-board',
          input: files(directory / 'board.adb'), output: 'stm32l475-ada-board.o',
          depend_files: files(directory / 'board.ads'),
          command: [python, files('build-aux/compile-stm32-ada.py'),
            '@INPUT@', '@OUTPUT@', ada_cc] + arm_cpu + ['-c', '-O2', '-gnat2022',
            '-ffunction-sections', '-fdata-sections', '-fno-stack-protector', '-fno-pie'])
        extra_kernel_objects += [board]
      else
        extra_kernel = files(board_dir / 'board.c')
      endif
      kernel_args += ['-DPOK_ARM_LAB', '-I' + meson.project_source_root() / board_dir]
      asm_args += ['-DPOK_ARM_LAB']
    endif
    if is_standalone_test
      kernel_args += ['-DPOK_NEEDS_SHUTDOWN=1']
      # The timed mutex fixture measures guest time from its partition.
      if scenario == 'standalone_mutexes_timed'
        kernel_args += ['-DPOK_NEEDS_GETTICK=1']
      endif
      receiver_filter = [standalone_tests[scenario][2]]
    endif
    if not is_example and not cross_arch
      if scenario == 'arinc653_module_clock'
        receiver_filter = ['[apex-clock] ']
        expected = files(directory / 'expected.txt')
      elif scenario == 'arinc653_idle'
        receiver_filter = ['[apex-idle] ']
        expected = files(directory / 'expected.txt')
      elif scenario == 'arinc653_errors' and get_option('apex_cold_restart_probe')
        expected = files(directory / 'expected-cold.txt')
      elif scenario == 'arinc653_sampling' and get_option('apex_sampling_expiry_probe')
        expected = files(directory / 'expected-expiry.txt')
        receiver_filter = ['[sampling-expiry] ']
      elif scenario.startswith('arinc653_process_start_overflow')
        expected = files(directory / 'expected-startup-overflow.txt')
      elif scenario in error_hm_restart_scenarios
        expected = files(directory /
          (scenario == 'arinc653_error_hm_cold_restart' ? 'expected-error-hm-cold-restart.txt' : 'expected-error-hm-restart.txt'))
      elif scenario == 'arinc653_error_module_handler'
        expected = files(directory / 'expected-error-module-handler.txt')
      elif scenario == 'arinc653_error_module_shutdown'
        expected = files(directory / 'expected-error-module-shutdown.txt')
      elif scenario == 'arinc653_error_module_fallback'
        expected = files(directory / 'expected-error-module-fallback.txt')
      elif scenario in fault_retry_scenarios
        expected = files(directory / 'expected-error-fault-retry.txt')
      elif scenario in ['arinc653_error_faulted', 'arinc653_error_faulted_aperiodic']
        expected = files(directory / 'expected-error-faulted.txt')
      elif scenario == 'arinc653_error_backlog'
        expected = files(directory / 'expected-error-backlog.txt')
      elif scenario == 'arinc653_error_backlog_overflow'
        expected = files(directory / 'expected-error-backlog-overflow.txt')
      elif scenario == 'arinc653_error_backlog_restart'
        expected = files(directory / 'expected-error-backlog-restart.txt')
      elif scenario == 'arinc653_error_backlog_cold_restart'
        expected = files(directory / 'expected-error-backlog-cold-restart.txt')
      elif scenario == 'arinc653_error_unread'
        expected = files(directory / 'expected-error-unread.txt')
      elif scenario in error_fallback_scenarios
        expected = files(directory /
          (scenario == 'arinc653_error_create_normal' ? 'expected-error-create-normal.txt' : 'expected-error-fallback.txt'))
      elif scenario == 'arinc653_queue_restart_init_send'
        expected = files(directory / 'expected-queue-init-send.txt')
      elif scenario == 'arinc653_queue_restart_handler_send'
        expected = files(directory / 'expected-queue-handler-send.txt')
      elif scenario == 'arinc653_queue_restart_handler_receive'
        expected = files(directory / 'expected-queue-handler-receive.txt')
      elif scenario.startswith('arinc653_queue_restart')
        expected = files(directory / (scenario.endswith('_grant') ? 'expected-queue-grant.txt' : 'expected-queue.txt'))
      else
        expected = files(directory / (scenario.startswith('smp_') ? 'meson-expected.txt' : 'expected.txt'))
      endif
    endif
  endif

  packed = custom_target(scenario + '-pack', input: partitions,
    output: [scenario + '-sizes.c', scenario + '-partitions.bin'],
    command: [python, pack, '@OUTPUT0@', '@OUTPUT1@', '@INPUT@'])
  metadata = static_library(scenario + '-metadata', packed[0],
    include_directories: kernel_includes, c_args: compile_args)
  # Link the size table and partition blob as distinct inputs; the linker
  # script places .archive2 where the kernel loader expects it.
  elf_format = ppc ? 'elf32-powerpc' : 'elf32-i386'
  elf_arch = ppc ? 'powerpc' : 'i386'
  if arm
    elf_format = 'elf32-littlearm'
    elf_arch = 'arm'
  elif riscv
    elf_format = 'elf32-littleriscv'
    elf_arch = 'riscv:rv32'
  elif sparc
    elf_format = 'elf32-sparc'
    elf_arch = 'sparc'
  endif
  archive = custom_target(scenario + '-archive', input: packed[1],
    output: scenario + '-archive.o', command: [objcopy, '-I', 'binary', '-O', elf_format,
      '-B', elf_arch, '--rename-section', '.data=.archive2,alloc,load,data,contents',
      '@INPUT@', '@OUTPUT@'])
  asm = static_library(scenario + '-asm', kernel_asm, asm_header,
    include_directories: kernel_includes, c_args: compile_args + ['-DASM_SOURCE=1'] + asm_args)
  if get_option('cheddar_trace')
    extra_kernel_args += ['-DPOK_NEEDS_INSTRUMENTATION']
  endif
  image = executable(scenario + '-pok.elf', kernel_c, kernel_header, archive, extra_kernel, objects: extra_kernel_objects,
    include_directories: kernel_includes, c_args: compile_args + kernel_args + extra_kernel_args,
    link_whole: [asm, metadata] + deployment_libs, link_args: link_args + ['-T', ld_dir / 'kernel.lds'],
    link_depends: kernel_lds)
  if scenario == 'mutex_ceiling'
    receiver_filter = ['[ceiling] ']
  endif
  if scenario.startswith('smp_')
    receiver_filter = ['--' + scenario.replace('_', '-')]
  endif
  # These fixtures rely on PIT timing; use the guest clock rather than
  # making test progress depend on how often the CI runner services QEMU.
  use_icount = local_middleware or is_standalone_test or scenario in [
    'arinc653_errors', 'arinc653_queue_restart', 'arinc653_queue_restart_grant', 'arinc653_queue_restart_init_send', 'arinc653_queue_restart_handler_send', 'arinc653_queue_restart_handler_receive', 'arinc653_time', 'arinc653_time_rr', 'spar_data_arrays', 'sched_fifo', 'smp_events', 'ocarina_middleware_queueing_timed',
    'ocarina_simulink', 'ocarina_arinc653_threads', 'mutex_ceiling', 'ocarina_case_study_sigada09',
  ]
  framed_queue_test = scenario.startswith('yaml-framed-queue-')
  if framed_queue_test and (rp2350_qemu or (arm and not rp2350 and not arm_rtt and qemu_arm.found()))
    framed_target = 'stm32'
    if rp2350_qemu
      framed_target = riscv ? 'hazard3' : 'pico-arm'
    endif
    framed_suffix = rp2350_qemu ? '-qemu' : ''
    test(scenario + framed_suffix, python, args: [files('build-aux/test-framed-queue.py'),
      (riscv ? qemu_riscv.full_path() : qemu_arm.full_path()), image, framed_target, scenario],
      timeout: 20)
  endif
  if rp2350_qemu and not framed_queue_test
    runner_mode = []
    if riscv
      runner_mode = ['riscv']
    endif
    if scenario in ['rp2350-sampling', 'rp2350-riscv-sampling']
      runner_mode += ['sampling']
    endif
    if scenario.startswith('small-apex-start-overflow')
      runner_mode += ['start-overflow']
    elif scenario in error_fallback_scenarios
      runner_mode += [scenario]
    elif scenario in ['small-apex-delayed-start', 'small-apex-periodic-start', 'small-apex-restart-delay']
      runner_mode += [scenario]
    elif scenario == 'small-apex-process-priority'
      runner_mode += ['process-priority']
    elif scenario in ['small-apex-event-broadcast', 'small-apex-event-reference']
      runner_mode += [scenario]
    elif scenario == 'small-apex-process-id'
      runner_mode += ['process-id']
    elif scenario in ['small-apex-ready-peer', 'small-apex-timed-sleeper']
      runner_mode += [scenario]
    elif scenario == 'small-apex-stop-self'
      runner_mode += ['stop-self']
    elif scenario == 'small-apex-report'
      runner_mode += ['report']
    elif scenario == 'small-apex-queue-handler-send'
      runner_mode += ['handler-send']
    elif scenario == 'small-apex-handler'
      runner_mode += ['handler']
    elif scenario in ['arinc653_idle', 'arinc653_module_clock']
      runner_mode += [scenario]
    elif scenario in small_numeric_scenarios
      runner_mode += [scenario]
      if scenario == 'small-apex-numeric' and get_option('apex_cold_restart_probe')
        runner_mode += ['cold-restart']
      endif
    elif scenario == 'small-apex-warm-restart'
      runner_mode += ['handler', 'warm-restart']
    elif scenario == 'small-apex-buffer'
      runner_mode += ['buffer']
    elif scenario == 'small-apex-buffer-blocking'
      runner_mode += ['buffer-blocking']
    elif scenario == 'small-apex-buffer-full-send'
      runner_mode += ['buffer-full-send']
    elif scenario == 'small-apex-buffer-copy-waiter'
      runner_mode += ['buffer-copy-waiter']
    elif scenario == 'small-apex-buffer-stop'
      runner_mode += ['buffer-stop']
    elif scenario == 'small-apex-buffer-stop-grant'
      runner_mode += ['buffer-stop-grant']
    elif scenario == 'small-apex-buffer-sender-stop'
      runner_mode += ['buffer-sender-stop']
    elif scenario == 'small-apex-buffer-sender-stop-grant'
      runner_mode += ['buffer-sender-stop-grant']
    elif scenario == 'small-apex-buffer-suspend'
      runner_mode += ['buffer-suspend']
    elif scenario == 'small-apex-buffer-sender-suspend'
      runner_mode += ['buffer-sender-suspend']
    elif scenario == 'small-apex-semaphore'
      runner_mode += ['semaphore']
    elif scenario == 'small-apex-semaphore-blocking'
      runner_mode += ['semaphore-blocking']
    elif scenario == 'small-apex-semaphore-lifecycle'
      runner_mode += ['semaphore-lifecycle']
    elif scenario == 'small-apex-semaphore-stop'
      runner_mode += ['semaphore-stop']
    endif
    if scenario == 'small-apex-blackboard'
      runner_mode += ['blackboard']
    elif scenario == 'small-apex-blackboard-blocking'
      runner_mode += ['blackboard-blocking']
    elif scenario == 'small-apex-blackboard-stop'
      runner_mode += ['blackboard-stop']
    elif scenario == 'small-apex-blackboard-suspend'
      runner_mode += ['blackboard-suspend']
    endif
    if scenario.startswith('apex-event-suspend-expiry-')
      runner_mode += ['event-expiry']
    elif scenario.startswith('apex-event-suspend-grant-')
      runner_mode += ['event-grant']
    elif scenario.startswith('apex-event-resume-pending-')
      runner_mode += ['event-resume-pending']
    endif
    test(scenario + '-qemu', python, args: [files('build-aux/test-rp2350.py'),
      (riscv ? qemu_riscv.full_path() : qemu_arm.full_path()), image] +
      runner_mode, timeout: 20)
  elif (rp2350 or riscv) and not rp2350_qemu
    bin = custom_target(scenario + '-bin', input: image,
      output: scenario + '-pok.bin', command: [objcopy, '-O', 'binary', '@INPUT@', '@OUTPUT@'])
    custom_target(scenario + '-uf2', input: bin, output: scenario + '-pok.uf2',
      command: [python, files('build-aux/rp2350-uf2.py'), '@INPUT@', '@OUTPUT@'] + (riscv ? ['riscv'] : []),
      build_by_default: true)
  endif
  if arm and not rp2350 and not arm_rtt and qemu_arm.found() and not framed_queue_test
    test(scenario, python, args: [files('build-aux/test-stm32l475.py'),
      qemu_arm.full_path(), image, scenario == 'small-apex-numeric' and get_option('apex_cold_restart_probe') ? 'small-apex-numeric-cold' : scenario], timeout: 20)
  endif
  if not is_example and not cross_arch and not (scenario == ocarina_scenario and ocarina_distributed)
    test(scenario, python, args: [runner, qemu.full_path(), image, expected] + receiver_filter +
      (use_icount ? ['--icount'] : []),
      is_parallel: not scenario.startswith('smp_'), timeout: 60)
  endif
endforeach

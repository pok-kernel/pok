# Ada screensaver milestone

This mixed-language build has its own AADL model and Ada screensaver.
The UART parser, display consumer and board driver are shared with the
[original C lab](../stm32l475-lab/README.md). This is not yet the
device-backed APEX-only lab.

From the repository root, using fresh output directories:

```sh
cargo build --locked --manifest-path tools/pok-aadl/Cargo.toml
tools/pok-aadl/target/debug/pok-aadl --stm32l475 stm32_lab::lab.arm \
  "$PWD/lab-ada-generated" examples/stm32l475-lab-ada/model.aadl \
  examples/stm32l475-schedule/pok-properties.aadl
meson setup build-lab-ada --cross-file build-aux/cross/b-l475e-iot01a.ini \
  -Dstm32l475_console=rtt -Dpok_examples=stm32l475-lab-ada \
  -Dspar_example=stm32l475-lab-ada -Dspar_output="$PWD/lab-ada-generated" \
  -Dstm32_ada_compiler=/path/to/arm-eabi-gcc
meson compile -C build-lab-ada
```

The board image is `build-lab-ada/example-stm32l475-lab-ada-pok.elf`.

If GNAT does
not have a default runtime, use a compiler wrapper that passes
`--RTS=/path/to/light-cortex-m4-runtime`. The GCC runtime directory must
expose `adainclude` and `adalib` (for GNAT FSF's light-cortex-m4
distribution, point them at `gnat` and `adalib` respectively).

The compiler must generate Cortex-M4 Thumb code with the soft-float ABI.
POK owns startup and links the Ada object without the binder or a board
runtime. The screensaver exports `main`, uses APEX sampling and `GET_TIME`,
and provides a local last-chance handler for failed Ada checks.

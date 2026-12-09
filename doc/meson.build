project('POK documentation', meson_version: '>=1.3.0')

reference = find_program('build-reference')
foreach format : ['html', 'pdf']
  run_target('doxygen-' + format,
    command: [reference, meson.current_build_dir() / ('reference-' + format), format])
endforeach

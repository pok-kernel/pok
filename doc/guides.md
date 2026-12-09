# Build the PDF guides

Install Inkscape and a TeX Live distribution with pdfLaTeX, and put
`ocarina-config` on PATH (for example, from `build-aux/ocarina/install`).
From the repository root:

```sh
doc/build-guides "$PWD/build-guides"
```

Choose a new output directory. The script writes `pok-user.pdf`,
`pok-devel.pdf`, and the intermediate files there without running
`make configure` or writing into the source directories. It does not build
the HTML editions or Doxygen reference manuals.

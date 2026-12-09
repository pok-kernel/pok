# Build the PDF guides

Install Inkscape and a TeX Live distribution with pdfLaTeX, and put
`ocarina-config` on PATH (for example, from `build-aux/ocarina/install`).
From the repository root:

```sh
doc/build-guides "$PWD/build-guides"
```

Choose a new output directory. The script writes `pok-user.pdf`,
`pok-devel.pdf`, and the intermediate files there without running
`make configure` or writing into the source directories.

For HTML editions, install LaTeX2HTML and the TeX Live `latex` and `dvips`
commands, then run:

```sh
doc/build-guides "$PWD/build-html" html
```

Open `pok-user-html/index.html` or `pok-devel-html/index.html` in the output.

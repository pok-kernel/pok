# Local source packaging

From a Git checkout, run `./misc/package-source HEAD /tmp/pok-source.tar.gz`.
It archives the specified committed tree with a commit-specific directory
prefix. It refuses to overwrite an existing output and does not tag, push,
publish, or include local build products. Extract the archive and run the
README's Meson commands from the extracted source tree.

This is a local packaging tool, not release authorization. Resolve
third-party redistribution questions before publishing an archive.

# Spar CI image pilot

This is an opt-in benchmark; it does not change the required checks.

Build and smoke-test from the repository root:

```sh
docker build --platform linux/amd64 -t spar-ci:pilot \
  -f .github/ci/spar-x86.Dockerfile .github/ci
docker run --rm --init -v "$PWD:/source:ro" spar-ci:pilot sh -ec '
  mkdir /work
  cp -a /source/. /work
  cd /work
  cargo build --locked --manifest-path tools/pok-aadl/Cargo.toml
  build-aux/spar/test-examples tools/pok-aadl/target/debug/pok-aadl /tmp/spar-tests
'
```

For the hosted trial, publish the image to `ghcr.io/pok-kernel/spar-ci`
as a public package so GitHub-hosted runners can pull it without secrets.
Once the benchmark workflow is available on the default branch, dispatch
it with the published manifest digest (omit the `sha256:` prefix).
Both jobs use the same source revision and run the same regression suite.
Compare total job time, including container initialization, across several
runs. Compare Cargo timings too: the image brings its own pinned Rust
toolchain instead of using the runner's Rust toolchain.

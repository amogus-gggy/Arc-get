# Arc-get

Native GitHub package support for [Arc 0.6.0](https://github.com/Vxiddev/Arc). Requires Git and the usual Arc build dependencies including libffi-dev. Run make in a clean checkout to clone Arc, patch the CLI and import resolver and compile ./arc. Run make test for local Git integration tests.

    make
    ./arc get github.com/user/repo
    ./arc main.arc

In main.arc use `IMPORT "github.com/user/repo"` for lib.arc or `IMPORT "github.com/user/repo/src/tools.arc"` for a specific file. Missing imports are downloaded on demand. Only import trusted code. Run from the project root. Commit arc.lock/ and ignore .arc/. Use ./arc get -u github.com/user/repo to advance the pinned commit. No Python required.

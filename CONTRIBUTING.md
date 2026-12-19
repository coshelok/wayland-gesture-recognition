# Contributing

WGR is an experimental C++ application under active development. Open an issue before substantial architectural changes; describe the user benefit, compositor constraints and testing approach.

## Getting started

1. Follow the build instructions in the [README](README.md).
2. Read [Architecture](docs/ARCHITECTURE.md) for a map of the files and a suggested reading order.
3. Read [Gestures](docs/GESTURES.md) before changing recognition or control behavior.
4. Build and run the registered tests with `ctest --test-dir build --output-on-failure`.

## Code guidelines

Use English for code and documentation. Target C++23. Write for someone who knows basic C++, including functions, structs, enums, simple classes, pointers, references, headers and common STL containers.

- Prefer direct control flow, small functions and names that describe what the code does.
- Explain the reasons behind gesture thresholds, timing constraints and external API requirements. Preserve algorithm quality and performance when improving readability.
- Keep advanced C++ features when they materially improve correctness, safety, performance or maintainability. For example, use RAII to release camera resources on every exit path.
- Keep gesture logic independent of capture and desktop backends. Avoid unnecessary dependencies and verify redistribution licenses for libraries and model files.

## Versioning

Every commit gets a new version, including documentation-only changes. Increment the patch number in `project(WGR VERSION ...)` in [CMakeLists.txt](CMakeLists.txt) in the same commit. Rebuild and check `./build/wgr --help`. Link to CMakeLists.txt when referring to the current version in documentation. Use explicit numbers for historical entries.

CMake passes `WGR_VERSION` only to [src/settings.cpp](src/settings.cpp), where `print_usage()` displays it. When only the version changes, an incremental build recompiles that file and relinks the executable.

## Pull requests

Submit focused pull requests with a description, test evidence or an explanation of why tests are not yet possible. Never include credentials, private camera footage or local calibration data. Clearly distinguish planned capabilities, implemented code and verified behavior. Update documentation when changing command-line options, gestures or component responsibilities.

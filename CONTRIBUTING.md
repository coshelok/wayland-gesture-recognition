# Contributing

WGR is an experimental C++ application under active development. Open an issue before substantial architectural changes; describe the user benefit, compositor constraints and testing approach.

## Getting started

1. Follow the build instructions in the [README](README.md).
2. Read [Architecture](docs/ARCHITECTURE.md) for a map of the files and a suggested reading order.
3. Read [Gestures](docs/GESTURES.md) before changing recognition or control behavior.
4. Build and run the registered tests with `ctest --test-dir build --output-on-failure`.

## Code guidelines

Use English for code and documentation. Target C++23, explicit resource ownership (RAII) and small testable modules. Prefer readable names, straightforward control flow and comments that explain why an operation is necessary. Keep gesture logic independent of capture and desktop backends. Avoid unnecessary dependencies and verify redistribution licenses for libraries and model files.

Submit focused pull requests with a description, test evidence or an explanation of why tests are not yet possible. Never include credentials, private camera footage or local calibration data. Clearly distinguish planned capabilities, implemented code and verified behavior. Update documentation when changing command-line options, gestures or component responsibilities.

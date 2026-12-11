# JOTOFix (experimental)

A dedicated native runtime for Jewels of the Oracle, based on ScummVM's Director engine and the existing Jewels compatibility work. This prototype targets the French Windows v2.00 original CD. Other editions are not yet validated.

## Build and test on Linux

```sh
./build-jotofix.sh
./JOTOFix --version
./JOTOFix --path="/path/to/original/CD" --detect
./JOTOFix --path="/path/to/original/CD"
```

Run from the build directory. By default the game data are read from `jewels/` and configuration from `JOTOFix.ini`, both relative to the working directory. No original game files are included. Keep the original CD file hierarchy. An installer, executable-relative paths, dedicated saves, Windows packaging and removal of unused source modules are future work.

The first reduced build retains the shared runtime and full Director interpreter until gameplay validation establishes which additional components can be removed. It excludes other engines and their detection tables from compilation. Generic palette experiments are deliberately excluded from this baseline.

## License

Derived from ScummVM, GPL-3.0-or-later. See COPYING, COPYRIGHT and the original source headers. Jewels of the Oracle and its original assets belong to their respective rights holders.

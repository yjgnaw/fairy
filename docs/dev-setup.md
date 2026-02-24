# Development Setup

## Tooling

- CMake >= 3.21
- MSVC (Visual Studio 2022 Build Tools recommended)
- Ninja or default Visual Studio generator
- Internet access on first configure (CMake FetchContent pulls `chess-library`)

## Suggested build modes

- Debug for development: symbols + assertions
- Release for benchmarking/search speed

## Dependencies

- `Disservin/chess-library` (pinned commit via CMake FetchContent)
- ONNX Runtime (CPU)
- Rust toolchain (for Bullet-based training scaffold in `tools/train/bullet`)
- Optional: unit test framework (Catch2 or GoogleTest)

## ONNX Runtime notes (Windows)

- Recommended install path is via vcpkg and a CMake toolchain file.
- Configure with `-DFAIRY_ENABLE_ONNXRUNTIME=ON` to compile ONNX inference.
- If ONNX Runtime is not discoverable by CMake, keep this option `OFF` and the engine will use deterministic fallback evaluation.

## Bullet training notes

- Bullet docs entry: `https://github.com/jw1912/bullet/blob/main/docs/0-contents.md`
- Local integration guide: `tools/train/bullet/README.md`

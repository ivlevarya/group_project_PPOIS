# MedSpase tests

The suite is written for the `frontend-anna` branch, which contains the current C++ core, the `pybind11` extension, and the FastAPI application.

## Contents

- `cpp/core_unit_tests.cpp` — standalone C++17 unit tests for domain models and utility functions.
- `api/test_api_contract.py` — pytest tests for API health/authentication, request validation, same-origin protection, and exception-to-HTTP mapping.
- `.github/workflows/ci.yml` — GitHub Actions workflow for building the native core and running both suites.
- `CMakeLists.testing.snippet.txt` — CMake block to register the C++ test executable with CTest.

## Add the C++ tests

Copy `tests/cpp/core_unit_tests.cpp` into the repository. Append the contents of `CMakeLists.testing.snippet.txt` to the root `CMakeLists.txt`.

The test executable links to the existing `medspase_lib` target and does not require GoogleTest or another external C++ test framework.

## Add the API tests

Copy `tests/api/test_api_contract.py` into the repository. The CI workflow builds `api.medspase_core` before importing `api.main`.

To run API tests locally after building the native module:

```bash
python -m pip install -r api/requirements.txt pytest pytest-cov httpx
MEDSPASE_JWT_SECRET="unit-test-secret-that-is-at-least-32-characters" \
  python -m pytest -q tests/api
```

## Run the C++ tests locally

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DMEDSPASE_PYTHON_OUTPUT_DIRECTORY="$PWD/api" \
  -Dpybind11_DIR="$(python -m pybind11 --cmakedir)"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The Python extension is needed to import the API module. The standalone C++ test executable itself only links the `medspase_lib` target.

## Notes

- These tests cover the behavior visible in the current implementation. They do not invent validation rules for clinical measurements.
- `Patient::getAge()` depends on the system's local date. It is intentionally not tested against a hard-coded expected age because that would make the test time-dependent.
- The C++ test runner exits with a non-zero code when any test fails, so CTest and GitHub Actions correctly fail the job.


cmake_minimum_required(VERSION 3.20)

project(MedSpase LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# C++ core library
add_library(medspase_lib STATIC
    project/database/Database.cpp

    project/models/User.cpp
    project/models/Patient.cpp
    project/models/MedicalRecord.cpp
    project/models/Analysis.cpp
    project/models/DailyMeasurement.cpp
    project/models/DoctorVisit.cpp
    project/models/MedicalCard.cpp
    project/models/Medication.cpp
    project/models/MedicationSchedule.cpp

    project/repositories/UserRepository.cpp
    project/repositories/PatientRepository.cpp
    project/repositories/AnalysisRepository.cpp
    project/repositories/DailyMeasurementRepository.cpp
    project/repositories/DoctorVisitRepository.cpp
    project/repositories/MedicationRepository.cpp

    project/services/PatientService.cpp

    project/utils/DateUtils.cpp
    project/utils/ValidationUtils.cpp

)

target_include_directories(medspase_lib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/project"
)

set(SQLITE_VENDOR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/project/external/sqlite")
if(EXISTS "${SQLITE_VENDOR_DIR}/sqlite3.c" AND EXISTS "${SQLITE_VENDOR_DIR}/sqlite3.h")
    target_sources(medspase_lib PRIVATE "${SQLITE_VENDOR_DIR}/sqlite3.c")
    target_include_directories(medspase_lib PUBLIC "${SQLITE_VENDOR_DIR}")
else()
    find_package(SQLite3 REQUIRED)
    target_link_libraries(medspase_lib PUBLIC SQLite::SQLite3)

    # Match the include paths shared with the Visual Studio project.
    set(SQLITE_INCLUDE_LAYOUT "${CMAKE_CURRENT_BINARY_DIR}/sqlite-include")
    file(MAKE_DIRECTORY "${SQLITE_INCLUDE_LAYOUT}/database")
    configure_file("${SQLite3_INCLUDE_DIR}/sqlite3.h"
        "${SQLITE_INCLUDE_LAYOUT}/external/sqlite/sqlite3.h" COPYONLY)
    target_include_directories(medspase_lib PRIVATE "${SQLITE_INCLUDE_LAYOUT}/database")
endif()

set_target_properties(medspase_lib PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

# Console application
add_executable(medspase_console
    project/main.cpp
)

if(DEFINED SQLITE_INCLUDE_LAYOUT)
    target_include_directories(medspase_console PRIVATE "${SQLITE_INCLUDE_LAYOUT}")
endif()

target_link_libraries(medspase_console PRIVATE
    medspase_lib
)

set_target_properties(medspase_console PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY
    "${CMAKE_CURRENT_SOURCE_DIR}/project"
)

# Python bindings

find_package(Python
    COMPONENTS Interpreter Development.Module
    REQUIRED
)

find_package(pybind11 CONFIG QUIET)
if(NOT pybind11_FOUND)
    execute_process(
        COMMAND "${Python_EXECUTABLE}" -m pybind11 --cmakedir
        OUTPUT_VARIABLE PYBIND11_CMAKE_DIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    find_package(pybind11 CONFIG REQUIRED PATHS "${PYBIND11_CMAKE_DIR}" NO_DEFAULT_PATH)
endif()

pybind11_add_module(medspase_core
    api/native/bindings.cpp
)

target_link_libraries(medspase_core PRIVATE
    medspase_lib
)

set(MEDSPASE_PYTHON_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/api" CACHE PATH
    "Output directory for the native Python module")
set_target_properties(medspase_core PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY
    "${MEDSPASE_PYTHON_OUTPUT_DIRECTORY}"
)

# Unit tests for the C++ domain core.
include(CTest)
if(BUILD_TESTING)
    add_executable(medspase_unit_tests
        tests/cpp/core_unit_tests.cpp
    )
    target_link_libraries(medspase_unit_tests PRIVATE medspase_lib)
    add_test(NAME medspase.unit COMMAND medspase_unit_tests)
endif()


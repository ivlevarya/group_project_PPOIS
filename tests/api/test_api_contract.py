import os
from datetime import datetime, timedelta, timezone

import jwt
import pytest
from fastapi import HTTPException
from fastapi.testclient import TestClient
from pydantic import ValidationError

# api.main validates the JWT secret while it is imported. Provide a dedicated
# test secret when the developer has not configured one locally.
if len(os.environ.get("MEDSPASE_JWT_SECRET", "")) < 32:
    os.environ["MEDSPASE_JWT_SECRET"] = "unit-test-secret-that-is-at-least-32-characters"

from api.main import (  # noqa: E402
    JWT_SECRET,
    ChangePasswordRequest,
    MeasurementValueRequest,
    PatientProfileRequest,
    app,
    call_patient_core,
    create_access_token,
    medspase_core,
)


@pytest.fixture()
def client():
    return TestClient(app)


def test_health_endpoint_reports_service_status(client):
    response = client.get("/health")

    assert response.status_code == 200
    assert response.json() == {"status": "ok", "service": "MedSpase API"}


def test_me_endpoint_requires_authentication(client):
    response = client.get("/auth/me")

    assert response.status_code == 401
    assert response.headers["www-authenticate"] == "Bearer"


def test_me_endpoint_accepts_a_valid_access_token(client):
    token = create_access_token(42)

    response = client.get("/auth/me", headers={"Authorization": f"Bearer {token}"})

    assert response.status_code == 200
    assert response.json() == {"id": 42}


def test_me_endpoint_rejects_an_expired_access_token(client):
    token = jwt.encode(
        {"sub": "42", "exp": datetime.now(timezone.utc) - timedelta(seconds=1)},
        JWT_SECRET,
        algorithm="HS256",
    )

    response = client.get("/auth/me", headers={"Authorization": f"Bearer {token}"})

    assert response.status_code == 401
    assert response.json()["detail"] == "Invalid or expired token"


def test_me_endpoint_rejects_a_token_with_non_positive_user_id(client):
    token = jwt.encode(
        {"sub": "0", "exp": datetime.now(timezone.utc) + timedelta(minutes=5)},
        JWT_SECRET,
        algorithm="HS256",
    )

    response = client.get("/auth/me", headers={"Authorization": f"Bearer {token}"})

    assert response.status_code == 401


def test_logout_rejects_a_cross_origin_request(client):
    response = client.post("/auth/logout", headers={"Origin": "https://attacker.example"})

    assert response.status_code == 403
    assert response.json()["detail"] == "Invalid request origin"


def test_register_rejects_mismatched_passwords_before_database_access(client):
    response = client.post(
        "/auth/register",
        json={
            "first_name": "Alice",
            "last_name": "Smith",
            "email": "alice@example.com",
            "password": "correct-horse-123",
            "confirm_password": "different-password",
            "accept_terms": True,
        },
    )

    assert response.status_code == 400
    assert response.json()["detail"] == "Passwords do not match"


def test_patient_profile_rejects_age_above_limit():
    with pytest.raises(ValidationError):
        PatientProfileRequest(first_name="Alice", last_name="Smith", age=121)


def test_patient_profile_rejects_non_positive_height():
    with pytest.raises(ValidationError):
        PatientProfileRequest(first_name="Alice", last_name="Smith", height_cm=0)


def test_patient_profile_rejects_blank_name():
    with pytest.raises(ValidationError):
        PatientProfileRequest(first_name="   ", last_name="Smith")


def test_measurement_request_rejects_non_finite_numbers():
    with pytest.raises(ValidationError):
        MeasurementValueRequest(value=float("nan"))

    with pytest.raises(ValidationError):
        MeasurementValueRequest(value=float("inf"))


def test_change_password_model_rejects_mismatched_confirmation():
    with pytest.raises(ValidationError):
        ChangePasswordRequest(
            current_password="old-password",
            new_password="new-password-123",
            confirm_password="different-password",
        )


def test_patient_core_not_found_maps_to_http_404():
    def raise_not_found(*_args):
        raise medspase_core.PatientResourceNotFound("Patient not found")

    with pytest.raises(HTTPException) as error:
        call_patient_core(raise_not_found)

    assert error.value.status_code == 404
    assert error.value.detail == "Patient not found"


def test_completed_analysis_conflict_maps_to_http_409():
    def raise_conflict(*_args):
        raise medspase_core.AnalysisAlreadyCompleted("Analysis is already completed")

    with pytest.raises(HTTPException) as error:
        call_patient_core(raise_conflict)

    assert error.value.status_code == 409
    assert error.value.detail == "Analysis is already completed"


def test_invalid_core_arguments_map_to_http_422():
    def raise_invalid_argument(*_args):
        raise ValueError("Invalid measurement")

    with pytest.raises(HTTPException) as error:
        call_patient_core(raise_invalid_argument)

    assert error.value.status_code == 422
    assert error.value.detail == "Invalid measurement"

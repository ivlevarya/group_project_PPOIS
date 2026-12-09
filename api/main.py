from pathlib import Path
from typing import Annotated, Literal

from argon2 import PasswordHasher
from fastapi import FastAPI, HTTPException, Depends, Path as PathParam
from fastapi.security import HTTPBearer, HTTPAuthorizationCredentials
from pydantic import BaseModel, EmailStr, Field, FiniteFloat, StringConstraints
import os
import jwt

from datetime import date, datetime, timedelta, timezone
from dotenv import load_dotenv


from api import medspase_core

app = FastAPI(title="MedSpase", version="0.1.0")
@app.get("/health", tags=["System"])
def health_check():
    return {
        "status": "ok",
        "service": "MedSpase API"
    }

bearer_scheme = HTTPBearer(auto_error=False)

DB_PATH = str(
    Path(__file__).resolve().parents[1]
    / "project"
    / "database"
    / "medspace.db"
)


password_hasher = PasswordHasher()

load_dotenv(Path(__file__).resolve().parents[1] / ".env")

DB_PATH = os.getenv("MEDSPASE_DB_PATH", DB_PATH)
JWT_SECRET = os.getenv("MEDSPASE_JWT_SECRET")

if not JWT_SECRET or len(JWT_SECRET) < 32:
    raise RuntimeError("JWT secret is not configured")


class RegisterRequest(BaseModel):
    first_name: str
    last_name: str
    email: EmailStr
    password: str = Field(min_length=8)
    confirm_password: str
    accept_terms: Literal[True]

class LoginRequest(BaseModel):
    email: EmailStr
    password: str


@app.post("/auth/register", status_code=201)
def register(request: RegisterRequest):

    if request.password != request.confirm_password:
        raise HTTPException(status_code=400, detail="Passwords do not match")

    first_name = request.first_name.strip()
    last_name = request.last_name.strip()
    email = str(request.email).lower()

    if not first_name or not last_name:
        raise HTTPException(status_code=400, detail="First name and last name are required")

    existing_user = medspase_core.get_user_by_email(DB_PATH, email)

    if existing_user is not None:
        raise HTTPException(status_code=409, detail="Email already registered")

    password_hash = password_hasher.hash(request.password)

    try:
        user_id = medspase_core.create_user(DB_PATH, first_name, last_name, email, password_hash)
    except Exception as exc:
        if "UNIQUE constraint failed" in str(exc):
            raise HTTPException(
                status_code=409,
                detail="Email already registered"
            ) from exc
        raise HTTPException(
            status_code=500,
            detail="Registration failed"
        ) from exc

    return {
        "id": user_id,
        "first_name": first_name,
        "last_name": last_name,
        "email": email
    }



from argon2.exceptions import VerifyMismatchError


def authenticate_user(email: str, password: str):
    user = medspase_core.get_user_by_email(DB_PATH, email)

    if user is None:
        return None

    try:
        password_hasher.verify(user["password_hash"],password)
    except VerifyMismatchError:
        return None

    return user


@app.post("/auth/login")
def login(request: LoginRequest):

    user = authenticate_user(str(request.email).lower(), request.password)

    if user is None:
        raise HTTPException(
            status_code=401,
            detail="Invalid email or password"
        )

    expires_at = (
        datetime.now(timezone.utc)
        + timedelta(minutes=45)
    )

    token = jwt.encode(
        {
            "sub": str(user["id"]),
            "exp": expires_at
        },
        JWT_SECRET,
        algorithm="HS256"
    )

    return {
        "access_token": token,
        "token_type": "bearer"
    }




def get_authenticated_user_id(
    credentials: HTTPAuthorizationCredentials | None = Depends(bearer_scheme)) -> int:

    if credentials is None:
        raise HTTPException(
            status_code=401,
            detail="Authentication required",
            headers={"WWW-Authenticate": "Bearer"}
        )

    try:
        payload = jwt.decode(
            credentials.credentials,
            JWT_SECRET,
            algorithms=["HS256"],
            options={"require": ["sub", "exp"]}
        )

        user_id = int(payload["sub"])

        if user_id <= 0:
            raise ValueError("Invalid user ID")

    except (jwt.InvalidTokenError, ValueError, TypeError):
        raise HTTPException(
            status_code=401,
            detail="Invalid or expired token",
            headers={"WWW-Authenticate": "Bearer"}
        )

    return user_id



@app.get("/auth/me")
def get_me(user_id: int = Depends(get_authenticated_user_id)):
    return {
        "id": user_id
    }


PatientId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
MeasurementTypeId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
AuthenticatedUserId = Annotated[int, Depends(get_authenticated_user_id)]


class PatientSummary(BaseModel):
    id: int
    name: str
    is_self: bool


class MeasurementTypeRequest(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
    unit: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]


class MeasurementTypeResponse(MeasurementTypeRequest):
    id: int
    builtin_code: str | None
    requires_secondary: bool


class MeasurementValueRequest(BaseModel):
    value: FiniteFloat
    secondary_value: FiniteFloat | None = None


class MeasurementResponse(MeasurementValueRequest):
    date: date


def call_measurement_core(action, *args):
    try:
        return action(DB_PATH, *args)
    except medspase_core.MeasurementResourceNotFound as exc:
        raise HTTPException(status_code=404, detail=str(exc)) from exc
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc


@app.get("/patients", response_model=list[PatientSummary])
def list_patients(user_id: AuthenticatedUserId):
    return medspase_core.list_patients(DB_PATH, user_id)


@app.get("/patients/{patient_id}/measurement-types", response_model=list[MeasurementTypeResponse])
def list_measurement_types(patient_id: PatientId, user_id: AuthenticatedUserId):
    return call_measurement_core(medspase_core.list_measurement_types, user_id, patient_id)


@app.post("/patients/{patient_id}/measurement-types", response_model=MeasurementTypeResponse,
          status_code=201)
def create_measurement_type(
    patient_id: PatientId, request: MeasurementTypeRequest, user_id: AuthenticatedUserId
):
    return call_measurement_core(
        medspase_core.create_measurement_type, user_id, patient_id, request.name, request.unit
    )


@app.put("/patients/{patient_id}/measurements/{measurement_type_id}/{measurement_date}",
         response_model=MeasurementResponse)
def save_measurement(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, measurement_date: date,
    request: MeasurementValueRequest, user_id: AuthenticatedUserId
):
    call_measurement_core(
        medspase_core.save_daily_measurement, user_id, patient_id, measurement_type_id,
        measurement_date.isoformat(), request.value, request.secondary_value
    )
    return MeasurementResponse(date=measurement_date, **request.model_dump())


@app.get("/patients/{patient_id}/measurements/{measurement_type_id}",
         response_model=list[MeasurementResponse])
def get_measurement_history(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, from_date: date, to_date: date,
    user_id: AuthenticatedUserId
):
    return call_measurement_core(
        medspase_core.get_measurement_history, user_id, patient_id, measurement_type_id,
        from_date.isoformat(), to_date.isoformat()
    )
